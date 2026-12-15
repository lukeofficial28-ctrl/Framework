#pragma once

#include "System/Core/CoreTypes.h"
#include "Engine/Data/GameConfigManager.h"

#include <filesystem>
#include <string>

namespace Game
{
    enum class BattleRankGrade : Engine::i32
    {
        C = 0,
        B = 1,
        A = 2,
        S = 3
    };

    struct BestRecordData
    {
        bool HasRecord = false;
        Engine::f32 BestTime = 99999.0f;
        Engine::i32 BestRank = 0;
        Engine::i32 BestScore = 0;
        Engine::i32 BestDodge = 0;
    };

    struct RankScoreBreakdown
    {
        Engine::i32 TimePoints = 0;
        Engine::i32 DodgePoints = 0;
        Engine::i32 HitModifier = 0;
        Engine::i32 TechniquePoints = 0;
        Engine::i32 TotalScore = 0;
        Engine::i32 RankSMinScore = 88;
        bool RequireZeroHits = true;
        bool MeetsScoreForS = false;
        bool MeetsNoHitForS = false;
    };

    // Ported from E:\FrameworkDx12 BattleRecordSystem (100% pure C++ + JSON, zero shaders).
    // Tracks clear time, hits taken, just dodges, max combo, poise breaks, counters,
    // computes S / A / B / C grade, and persists best_record.json.
    class BattleRecordSystem final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        void BindConfig(const Engine::Serialization::GameFlowConfig* config) noexcept { m_config = config; }
        [[nodiscard]] const Engine::Serialization::GameFlowConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::GameFlowConfig kDefault{};
            return m_config ? *m_config : kDefault;
        }
        void StartBattle() noexcept;
        void EndBattle() noexcept;
        void Update(Engine::f32 deltaTimeSec) noexcept;

        void RecordHitTaken() noexcept { if (m_active) ++m_hitsTaken; }
        void RecordJustDodge() noexcept { if (m_active) ++m_justDodges; }
        void RecordComboHit(Engine::i32 currentCombo) noexcept
        {
            if (m_active && currentCombo > m_maxCombo) m_maxCombo = currentCombo;
        }
        void RecordPoiseBreak() noexcept { if (m_active) ++m_poiseBreaks; }
        void RecordCounterHit() noexcept { if (m_active) ++m_counterHits; }
        void RecordFlashCounter() noexcept { if (m_active) ++m_flashCounters; }
        void RecordEnemyDefeated() noexcept { if (m_active) ++m_enemiesDefeated; }

        [[nodiscard]] bool IsActive() const noexcept { return m_active; }
        [[nodiscard]] Engine::f32 GetBattleTime() const noexcept { return m_battleTime; }
        [[nodiscard]] Engine::i32 GetJustDodgeCount() const noexcept { return m_justDodges; }
        [[nodiscard]] Engine::i32 GetHitTakenCount() const noexcept { return m_hitsTaken; }
        [[nodiscard]] Engine::i32 GetEnemiesDefeated() const noexcept { return m_enemiesDefeated; }
        [[nodiscard]] Engine::i32 GetMaxCombo() const noexcept { return m_maxCombo; }
        [[nodiscard]] Engine::i32 GetPoiseBreakCount() const noexcept { return m_poiseBreaks; }
        [[nodiscard]] Engine::i32 GetCounterHitCount() const noexcept { return m_counterHits; }
        [[nodiscard]] Engine::i32 GetFlashCounterCount() const noexcept { return m_flashCounters; }

        [[nodiscard]] RankScoreBreakdown CalculateScoreBreakdown() const noexcept;
        [[nodiscard]] Engine::i32 CalculateRankScore() const noexcept;
        [[nodiscard]] BattleRankGrade CalculateRank() const noexcept;
        [[nodiscard]] const char* GetRankString() const noexcept;
        static const char* RankToString(Engine::i32 tier) noexcept;

        bool CommitClearAndCheckNewRecord(bool isExStage = false);
        void MarkTutorialCleared();
        void ResetSaveData();
        [[nodiscard]] bool IsTutorialCleared() const noexcept { return m_tutorialCleared; }
        [[nodiscard]] bool WasGameJustUnlockedThisClear() const noexcept { return m_lastClearUnlockedGame; }
        [[nodiscard]] const BestRecordData& GetBestRecord() const noexcept { return m_bestRecord; }
        [[nodiscard]] const BestRecordData& GetExBestRecord() const noexcept { return m_exBestRecord; }
        [[nodiscard]] bool IsExStageUnlocked() const noexcept
        {
            return m_bestRecord.HasRecord && m_bestRecord.BestRank >= static_cast<Engine::i32>(BattleRankGrade::S);
        }
        [[nodiscard]] bool WasLastClearNewRecord() const noexcept { return m_lastClearNewRecord; }
        [[nodiscard]] bool WasExJustUnlockedThisClear() const noexcept { return m_lastClearUnlockedEx; }
        [[nodiscard]] std::string FormatBestRecordSummary() const;
        [[nodiscard]] std::string FormatExBestRecordSummary() const;

    private:
        void LoadBestRecord();
        void SaveBestRecord() const;

        std::filesystem::path m_saveFilePath;
        BestRecordData m_bestRecord{};
        BestRecordData m_exBestRecord{};
        bool m_tutorialCleared = false;
        bool m_active = false;
        bool m_lastClearNewRecord = false;
        bool m_lastClearUnlockedEx = false;
        bool m_lastClearUnlockedGame = false;
        Engine::f32 m_battleTime = 0.0f;
        Engine::i32 m_justDodges = 0;
        Engine::i32 m_hitsTaken = 0;
        Engine::i32 m_enemiesDefeated = 0;
        Engine::i32 m_maxCombo = 0;
        Engine::i32 m_poiseBreaks = 0;
        Engine::i32 m_counterHits = 0;
        Engine::i32 m_flashCounters = 0;
        const Engine::Serialization::GameFlowConfig* m_config = nullptr;
    };
} // namespace Game
