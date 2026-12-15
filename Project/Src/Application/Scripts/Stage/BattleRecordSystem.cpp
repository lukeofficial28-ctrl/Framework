#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "System/Core/Logger.h"
#include "System/Serialization/JsonCodec.h"

#include <algorithm>
#include <cstdio>

namespace Game
{
    void BattleRecordSystem::Initialize(const std::filesystem::path& projectRoot)
    {
        m_saveFilePath = projectRoot / "UserData" / "Save" / "best_record.json";
        LoadBestRecord();
    }

    void BattleRecordSystem::StartBattle() noexcept
    {
        m_active = true;
        m_lastClearNewRecord = false;
        m_lastClearUnlockedEx = false;
        m_battleTime = 0.0f;
        m_justDodges = 0;
        m_hitsTaken = 0;
        m_enemiesDefeated = 0;
        m_maxCombo = 0;
        m_poiseBreaks = 0;
        m_counterHits = 0;
        m_flashCounters = 0;
    }

    void BattleRecordSystem::EndBattle() noexcept
    {
        m_active = false;
    }

    void BattleRecordSystem::Update(Engine::f32 deltaTimeSec) noexcept
    {
        if (m_active && deltaTimeSec > 0.0f)
        {
            m_battleTime += deltaTimeSec;
        }
    }

    RankScoreBreakdown BattleRecordSystem::CalculateScoreBreakdown() const noexcept
    {
        const auto& cfg = GetConfig();
        RankScoreBreakdown bd{};
        bd.TimePoints = cfg.TimeScoreC;
        if (m_battleTime <= cfg.TimeTierSSec)      bd.TimePoints = cfg.TimeScoreS;
        else if (m_battleTime <= cfg.TimeTierASec) bd.TimePoints = cfg.TimeScoreA;
        else if (m_battleTime <= cfg.TimeTierBSec) bd.TimePoints = cfg.TimeScoreB;

        bd.DodgePoints = std::min(cfg.JustDodgeMaxPoints, m_justDodges * cfg.JustDodgePointsEach);

        if (m_hitsTaken == 0)      bd.HitModifier = cfg.HitsZeroBonus;
        else if (m_hitsTaken <= 1) bd.HitModifier = cfg.HitsOneBonus;
        else if (m_hitsTaken <= 3) bd.HitModifier = cfg.HitsThreePenalty;
        else if (m_hitsTaken <= 6) bd.HitModifier = cfg.HitsSixPenalty;
        else                       bd.HitModifier = cfg.HitsManyPenalty;

        const Engine::i32 poisePts = std::min(cfg.PoiseBreakMaxPoints, m_poiseBreaks * cfg.PoiseBreakPointsEach);
        const Engine::i32 counterPts = std::min(cfg.CounterMaxPoints, (m_counterHits + m_flashCounters) * cfg.CounterPointsEach);
        const Engine::i32 comboPts = (m_maxCombo >= cfg.MaxComboThreshold) ? cfg.MaxComboBonus : 0;
        bd.TechniquePoints = poisePts + counterPts + comboPts;

        bd.TotalScore = std::clamp(bd.TimePoints + bd.DodgePoints + bd.HitModifier + bd.TechniquePoints, 0, 100);
        bd.RankSMinScore = cfg.RankSMinScore;
        bd.RequireZeroHits = cfg.RankSRequireZeroHits;
        bd.MeetsScoreForS = (bd.TotalScore >= cfg.RankSMinScore);
        bd.MeetsNoHitForS = (!cfg.RankSRequireZeroHits || m_hitsTaken == 0);
        return bd;
    }

    Engine::i32 BattleRecordSystem::CalculateRankScore() const noexcept
    {
        return CalculateScoreBreakdown().TotalScore;
    }

    BattleRankGrade BattleRecordSystem::CalculateRank() const noexcept
    {
        const auto& cfg = GetConfig();
        const Engine::i32 score = CalculateRankScore();
        if (score >= cfg.RankSMinScore && (!cfg.RankSRequireZeroHits || m_hitsTaken == 0)) return BattleRankGrade::S;
        if (score >= cfg.RankAMinScore) return BattleRankGrade::A;
        if (score >= cfg.RankBMinScore) return BattleRankGrade::B;
        return BattleRankGrade::C;
    }

    const char* BattleRecordSystem::RankToString(Engine::i32 tier) noexcept
    {
        switch (tier)
        {
        case 3:  return "S";
        case 2:  return "A";
        case 1:  return "B";
        default: return "C";
        }
    }

    const char* BattleRecordSystem::GetRankString() const noexcept
    {
        return RankToString(static_cast<Engine::i32>(CalculateRank()));
    }

    bool BattleRecordSystem::CommitClearAndCheckNewRecord(bool isExStage)
    {
        m_active = false;
        const Engine::i32 score = CalculateRankScore();
        const Engine::i32 rank = static_cast<Engine::i32>(CalculateRank());
        const Engine::f32 validTime = std::max(1.0f, m_battleTime);
        const bool wasExUnlockedBefore = IsExStageUnlocked();

        BestRecordData& target = isExStage ? m_exBestRecord : m_bestRecord;
        bool isNew = false;
        if (!target.HasRecord)
        {
            isNew = true;
        }
        else if (rank > target.BestRank ||
                 (rank == target.BestRank && score > target.BestScore) ||
                 (rank == target.BestRank && score == target.BestScore && validTime < target.BestTime))
        {
            isNew = true;
        }

        if (isNew)
        {
            target.HasRecord = true;
            target.BestTime = validTime;
            target.BestRank = rank;
            target.BestScore = score;
            target.BestDodge = m_justDodges;
            SaveBestRecord();
        }
        m_lastClearNewRecord = isNew;
        m_lastClearUnlockedGame = false;
        m_lastClearUnlockedEx = (!isExStage && !wasExUnlockedBefore && IsExStageUnlocked());
        if (m_lastClearUnlockedEx)
        {
            ENGINE_LOG_INFO("BattleRecord", "Stage 1 Rank S achieved -> EX STAGE UNLOCKED!");
        }
        return isNew;
    }

    void BattleRecordSystem::MarkTutorialCleared()
    {
        EndBattle();
        const bool wasCleared = m_tutorialCleared;
        m_tutorialCleared = true;
        m_lastClearNewRecord = false;
        m_lastClearUnlockedEx = false;
        m_lastClearUnlockedGame = !wasCleared;
        SaveBestRecord();
        ENGINE_LOG_INFO("BattleRecord", "Tutorial completed -> GAME MODE UNLOCKED!");
    }

    void BattleRecordSystem::ResetSaveData()
    {
        m_bestRecord = {};
        m_exBestRecord = {};
        m_tutorialCleared = false;
        m_lastClearNewRecord = false;
        m_lastClearUnlockedEx = false;
        m_lastClearUnlockedGame = false;
        if (!m_saveFilePath.empty())
        {
            std::error_code ec;
            std::filesystem::remove(m_saveFilePath, ec);
        }
        ENGINE_LOG_INFO("BattleRecord", "Save data reset by user (best_record.json removed).");
    }

    std::string BattleRecordSystem::FormatExBestRecordSummary() const
    {
        if (!m_exBestRecord.HasRecord)
        {
            return "EX // NO CLEAR RECORD";
        }
        const int totalSec = static_cast<int>(m_exBestRecord.BestTime);
        const int mins = totalSec / 60;
        const int secs = totalSec % 60;
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "EX BEST RANK %s // %02d:%02d (%d PTS)",
            RankToString(m_exBestRecord.BestRank), mins, secs, m_exBestRecord.BestScore);
        return buf;
    }

    std::string BattleRecordSystem::FormatBestRecordSummary() const
    {
        if (!m_bestRecord.HasRecord)
        {
            return "NO CLEAR RECORD YET";
        }
        const int totalSec = static_cast<int>(m_bestRecord.BestTime);
        const int mins = totalSec / 60;
        const int secs = totalSec % 60;
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "BEST RANK %s // %02d:%02d (%d PTS)",
            RankToString(m_bestRecord.BestRank), mins, secs, m_bestRecord.BestScore);
        return buf;
    }

    void BattleRecordSystem::LoadBestRecord()
    {
        m_bestRecord = {};
        m_exBestRecord = {};
        m_tutorialCleared = false;
        if (m_saveFilePath.empty() || !std::filesystem::exists(m_saveFilePath))
        {
            return;
        }
        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(m_saveFilePath))
        {
            return;
        }
        m_tutorialCleared = doc.GetBool("tutorialCleared", false);
        m_bestRecord.HasRecord = doc.GetBool("hasRecord", false);
        m_bestRecord.BestTime = doc.GetFloat("bestTime", 99999.0f);
        m_bestRecord.BestRank = doc.GetInt("bestRank", 0);
        m_bestRecord.BestScore = doc.GetInt("bestScore", 0);
        m_bestRecord.BestDodge = doc.GetInt("bestDodge", 0);
        m_exBestRecord.HasRecord = doc.GetBool("exHasRecord", false);
        m_exBestRecord.BestTime = doc.GetFloat("exBestTime", 99999.0f);
        m_exBestRecord.BestRank = doc.GetInt("exBestRank", 0);
        m_exBestRecord.BestScore = doc.GetInt("exBestScore", 0);
        m_exBestRecord.BestDodge = doc.GetInt("exBestDodge", 0);
    }

    void BattleRecordSystem::SaveBestRecord() const
    {
        if (m_saveFilePath.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(m_saveFilePath.parent_path(), ec);

        System::Serialization::JsonDocument doc;
        auto& root = doc.Raw();
        auto& alloc = root.GetAllocator();
        root.AddMember("tutorialCleared", m_tutorialCleared, alloc);
        root.AddMember("hasRecord", m_bestRecord.HasRecord, alloc);
        root.AddMember("bestTime", m_bestRecord.BestTime, alloc);
        root.AddMember("bestRank", m_bestRecord.BestRank, alloc);
        root.AddMember("bestScore", m_bestRecord.BestScore, alloc);
        root.AddMember("bestDodge", m_bestRecord.BestDodge, alloc);
        root.AddMember("exHasRecord", m_exBestRecord.HasRecord, alloc);
        root.AddMember("exBestTime", m_exBestRecord.BestTime, alloc);
        root.AddMember("exBestRank", m_exBestRecord.BestRank, alloc);
        root.AddMember("exBestScore", m_exBestRecord.BestScore, alloc);
        root.AddMember("exBestDodge", m_exBestRecord.BestDodge, alloc);
        doc.SaveToFile(m_saveFilePath, true);
        ENGINE_LOG_INFO("BattleRecord", "Saved best record: " + FormatBestRecordSummary());
    }
} // namespace Game
