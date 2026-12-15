#include "Application/Scripts/Stage/StageDirector.h"
#include "System/Core/Logger.h"

#include <algorithm>
#include <cmath>

namespace Game
{
    void StageDirector::SetBarrierLocked(Engine::Scene::World& world, const std::string& barrierId, bool locked)
    {
        for (auto& link : m_barriers)
        {
            if (link.BarrierId == barrierId)
            {
                if (auto* ent = world.FindEntity(link.EntityId))
                {
                    ent->MeshRenderer.Enabled = false;
                    ent->BoxCollider.Enabled = locked;
                }
            }
        }
    }

    void StageDirector::ShowBanner(const std::string& title, const std::string& subtitle, Engine::f32 durationSec)
    {
        m_bannerTitle = title;
        m_bannerSubtitle = subtitle;
        m_bannerTimer = durationSec;
    }

    void StageDirector::ResetForPlay(
        const CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager)
    {
        if (!m_loaded) return;

        m_defeatedStageEnemies = 0;
        m_bannerTimer = 0.0f;
        m_unlockedBarrierEvents.clear();

        // Re-link barriers by name (handles World copy/restore snapshot cleanly!)
        // Only keep an initialLocked barrier closed if at least one active stage mission references it
        // (keeps Barrier_1A locked in StageTutorial while leaving it open in Stage1 so player walks up to Area 2 cleanly).
        auto isBarrierUsedByMissions = [&](const std::string& barrierId) -> bool
        {
            for (const auto& m : m_missions)
            {
                for (const auto& b : m.LockBarriers)          if (b == barrierId) return true;
                for (const auto& b : m.UnlockBarriersOnClear) if (b == barrierId) return true;
            }
            return false;
        };
        for (auto& link : m_barriers)
        {
            for (auto& ent : world.GetEntities())
            {
                if (ent.Active && ent.Name.find(link.BarrierId) != std::string::npos)
                {
                    link.EntityId = ent.Id;
                    break;
                }
            }
            const bool shouldLockInitially = link.InitialLocked && isBarrierUsedByMissions(link.BarrierId);
            SetBarrierLocked(world, link.BarrierId, shouldLockInitially);
        }

        // Reset mission states and start autoStart missions
        for (std::size_t i = 0; i < m_missions.size(); ++i)
        {
            m_missions[i].State = StageMissionState::Locked;
            m_missions[i].SpawnedEnemyIds.clear();
        }

        audioManager.PlayBGM(m_stageBGMKey, 0.34f);

        bool startedAnyMission = false;
        for (std::size_t i = 0; i < m_missions.size(); ++i)
        {
            if (m_missions[i].AutoStart)
            {
                StartMission(i, characterLibrary, world, audioManager);
                startedAnyMission = true;
            }
        }
        if (!startedAnyMission && !m_missions.empty())
        {
            ShowBanner("SECTOR 01 : RUINED DISTRICT", "階段を昇り第1戦闘エリアへ進撃せよ", 3.8f);
        }

        // Start 8-Step Comprehensive Tutorial Protocol if Area1_Tutorial_Monster is present
        m_tutorialStep = TutorialStep::Inactive;
        m_tutorialComboProgress = 0;
        m_tutorialJustDodgeBaseline = 0;
        m_tutorialSwappedSpeed = false;
        m_tutorialSwappedHeavy = false;
        m_tutorialJustDodgeDone = false;
        m_tutorialClearFlashTimer = 0.0f;
        m_tutorialUltFilled = false;
        m_tutorialTitle.clear();
        m_tutorialSubtitle.clear();

        if (auto* tutEnemy = world.FindEntityByName("Area1_Tutorial_Monster"))
        {
            tutEnemy->Combat.MinHP = 1.0f; // Keep alive until Step 8 ULT finish
            tutEnemy->EnemyAI.CanAttack = false;
            tutEnemy->EnemyAI.MoveSpeed = 0.0f;
            tutEnemy->EnemyAI.IsAttacking = false;
            m_tutorialStep = TutorialStep::LockOn;
            RefreshTutorialTexts();
            m_bannerTimer = 0.0f; // Let the dedicated Tutorial HUD guide take top-center cleanly
        }
    }

    void StageDirector::RefreshTutorialTexts()
    {
        switch (m_tutorialStep)
        {
        case TutorialStep::LockOn:
            m_tutorialTitle = "{ 1/7 : ロックオン }";
            m_tutorialSubtitle = "[中クリック / Q / F] で敵をロックオンしよう! (複数敵はホイール・Z/Xで切替)";
            break;
        case TutorialStep::Combo4:
            m_tutorialTitle = "{ 2/7 : 4段連撃コンボ }";
            m_tutorialSubtitle = "[左クリック] を4回連打して基本4段コンボを決めよう! (" +
                std::to_string(m_tutorialComboProgress) + " / 4)";
            break;
        case TutorialStep::StanceSwitch:
        {
            const std::string spTag = m_tutorialSwappedSpeed ? "[2]連撃:済" : "[2]連撃:未";
            const std::string hvTag = m_tutorialSwappedHeavy ? "[1]重撃:済" : "[1]重撃:未";
            m_tutorialTitle = "{ 3/7 : 構え切替 & スイッチ斬り }";
            m_tutorialSubtitle = spTag + " / " + hvTag + " — [2]高速·被ダメ+35% と [1]重撃·被ダメ-15% を切替! (攻撃中切替でスイッチ斬り)";
            break;
        }
        case TutorialStep::JumpPlunge:
            m_tutorialTitle = "{ 4/7 : ジャンプ & 落下攻撃 }";
            m_tutorialSubtitle = "[SPACE] でジャンプし、空中で [左クリック] を押して落下攻撃を叩き込め! (CT 3.5s)";
            break;
        case TutorialStep::DashAttack:
            m_tutorialTitle = "{ 5/7 : 回避 & ダッシュ斬り }";
            m_tutorialSubtitle = "[SHIFT / 右クリック] で回避し、回避直後に [左クリック] で踏み込むダッシュ攻撃を当てよう!";
            break;
        case TutorialStep::JustDodgeCounter:
            m_tutorialTitle = "{ 6/7 : ジャスト回避 & 閃光カウンター }";
            m_tutorialSubtitle = m_tutorialJustDodgeDone
                ? "ジャスト回避成功! 今すぐ [左クリック] で瞬間ワープ斬り「閃光カウンター」を決めろ!"
                : "敵の攻撃直前に [SHIFT / 右クリック] でジャスト回避 → 直後に [左クリック] で閃光カウンター!";
            break;
        case TutorialStep::UltFinish:
            m_tutorialTitle = "{ 7/7 : 必殺技フィニッシュ }";
            m_tutorialSubtitle = "[R] キーで必殺技「雷光一閃」を放ち、訓練個体を撃破してプロトコルを完了せよ!";
            break;
        default:
            m_tutorialTitle.clear();
            m_tutorialSubtitle.clear();
            break;
        }
    }

    void StageDirector::UpdateTutorial(
        Engine::f32 deltaTimeSec,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager,
        PlayerBase& playerBase)
    {
        if (!IsTutorialActive())
        {
            return;
        }

        if (m_tutorialClearFlashTimer > 0.0f)
        {
            m_tutorialClearFlashTimer = std::max(0.0f, m_tutorialClearFlashTimer - deltaTimeSec);
        }

        auto* player = CharacterBase::FindPlayer(world);
        auto* tutEnemy = world.FindEntityByName("Area1_Tutorial_Monster");
        if (!player || !tutEnemy || !tutEnemy->Active || tutEnemy->Combat.IsDead)
        {
            m_tutorialStep = TutorialStep::Completed;
            RefreshTutorialTexts();
            return;
        }

        // Wait until Stand-Up Intro finishes before advancing tutorial conditions
        if (playerBase.IsInIntro())
        {
            tutEnemy->EnemyAI.CanAttack = false;
            tutEnemy->EnemyAI.MoveSpeed = 0.0f;
            return;
        }

        // Tutorial safety: Player NEVER loses HP during Tutorial!
        if (player->Combat.CurrentHP < player->Combat.MaxHP)
        {
            player->Combat.CurrentHP = player->Combat.MaxHP;
        }

        // Tutorial_Monster behavior:
        // - Steps 1..6 & Step 8: stay passive (only face player, zero disruption while learning offense)
        // - Step 7 (JustDodgeCounter): attack cleanly so player practices Just Dodge -> Flash Counter!
        const bool allowTutAttack = (m_tutorialStep == TutorialStep::JustDodgeCounter);
        tutEnemy->EnemyAI.CanAttack = allowTutAttack;
        tutEnemy->EnemyAI.MoveSpeed = allowTutAttack ? 2.6f : 0.0f;
        if (!allowTutAttack && tutEnemy->EnemyAI.IsAttacking)
        {
            tutEnemy->EnemyAI.IsAttacking = false;
            tutEnemy->EnemyAI.HasSuperArmor = false;
            tutEnemy->EnemyAI.CurrentAttackPhase = 0;
        }

        if (m_tutorialStep != TutorialStep::UltFinish)
        {
            tutEnemy->Combat.MinHP = 1.0f;
        }
        else
        {
            const bool inUlt = playerBase.IsUltActive();
            tutEnemy->Combat.MinHP = inUlt ? 0.0f : 1.0f;
            if (!inUlt && playerBase.GetUltPoints() < 1.0f)
            {
                playerBase.ForceFillUlt();
            }
        }

        auto advanceStep = [&](TutorialStep next)
        {
            m_tutorialStep = next;
            m_tutorialClearFlashTimer = 0.85f;
            audioManager.PlayCue("TutorialStep");
            playerBase.ClearTutorialActionFlags();

            if (next == TutorialStep::Combo4)
            {
                m_tutorialComboProgress = 0;
            }
            else if (next == TutorialStep::StanceSwitch)
            {
                m_tutorialSwappedSpeed = false;
                m_tutorialSwappedHeavy = false;
            }
            else if (next == TutorialStep::JumpPlunge)
            {
                playerBase.ResetPlungeCooldown();
            }
            else if (next == TutorialStep::JustDodgeCounter)
            {
                m_tutorialJustDodgeBaseline = playerBase.GetJustDodgeCount();
                m_tutorialJustDodgeDone = false;
                tutEnemy->EnemyAI.CanAttack = true;
                tutEnemy->EnemyAI.MoveSpeed = 2.6f;
                tutEnemy->EnemyAI.CooldownTimer = 0.35f;
            }
            else if (next == TutorialStep::UltFinish)
            {
                tutEnemy->EnemyAI.CanAttack = false;
                tutEnemy->EnemyAI.MoveSpeed = 0.0f;
                tutEnemy->EnemyAI.IsAttacking = false;
                tutEnemy->Combat.MinHP = 1.0f;
                if (!m_tutorialUltFilled)
                {
                    m_tutorialUltFilled = true;
                    playerBase.ForceFillUlt();
                }
            }
            RefreshTutorialTexts();
        };

        switch (m_tutorialStep)
        {
        case TutorialStep::LockOn:
            if (playerBase.IsLockedOn())
            {
                advanceStep(TutorialStep::Combo4);
            }
            break;

        case TutorialStep::Combo4:
        {
            const Engine::i32 hitStep = playerBase.ConsumeComboHitStep();
            if (hitStep > 0)
            {
                if (hitStep == m_tutorialComboProgress + 1)      m_tutorialComboProgress = hitStep;
                else if (hitStep == 1)                           m_tutorialComboProgress = 1;
                else if (hitStep > m_tutorialComboProgress)      m_tutorialComboProgress = hitStep;
                RefreshTutorialTexts();
                if (m_tutorialComboProgress >= 4)
                {
                    advanceStep(TutorialStep::StanceSwitch);
                }
            }
            break;
        }

        case TutorialStep::StanceSwitch:
        {
            bool changed = false;
            if (playerBase.ConsumeSwappedToSpeed()) { m_tutorialSwappedSpeed = true; changed = true; }
            if (playerBase.ConsumeSwappedToHeavy()) { m_tutorialSwappedHeavy = true; changed = true; }
            const bool switchSlash = playerBase.ConsumeSwitchSlashTriggered();
            if (switchSlash || (m_tutorialSwappedSpeed && m_tutorialSwappedHeavy))
            {
                advanceStep(TutorialStep::JumpPlunge);
            }
            else if (changed)
            {
                RefreshTutorialTexts();
            }
            break;
        }

        case TutorialStep::JumpPlunge:
            if (playerBase.ConsumePlungeImpact())
            {
                advanceStep(TutorialStep::DashAttack);
            }
            break;

        case TutorialStep::DashAttack:
            if (playerBase.ConsumeDashAttackHit())
            {
                advanceStep(TutorialStep::JustDodgeCounter);
            }
            break;

        case TutorialStep::JustDodgeCounter:
            if (!m_tutorialJustDodgeDone && playerBase.GetJustDodgeCount() > m_tutorialJustDodgeBaseline)
            {
                m_tutorialJustDodgeDone = true;
                RefreshTutorialTexts();
            }
            if (playerBase.ConsumeFlashCounterTriggered())
            {
                advanceStep(TutorialStep::UltFinish);
            }
            break;

        case TutorialStep::UltFinish:
            if (!m_tutorialUltFilled)
            {
                m_tutorialUltFilled = true;
                playerBase.ForceFillUlt();
            }
            break;

        default:
            break;
        }
    }

    void StageDirector::StartMission(
        std::size_t index,
        const CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager)
    {
        if (index >= m_missions.size()) return;
        auto& m = m_missions[index];
        if (m.State != StageMissionState::Locked) return;

        m.State = StageMissionState::Active;
        m.SpawnedEnemyIds.clear();

        for (const auto& bId : m.LockBarriers)
        {
            SetBarrierLocked(world, bId, true);
        }

        for (const auto& wave : m.Waves)
        {
            if (auto* existing = world.FindEntityByName(wave.EntityName))
            {
                m.SpawnedEnemyIds.push_back(existing->Id);
            }
            else if (const auto* arch = characterLibrary.FindById(wave.CharacterId))
            {
                const auto id = CharacterBase::SpawnCharacter(world, *arch, wave.EntityName, wave.Position, wave.YawDeg);
                m.SpawnedEnemyIds.push_back(id);
            }
        }

        if (!m.BGMOverride.empty())
        {
            audioManager.PlayBGM(m.BGMOverride, 0.40f);
            if (!m.AutoStart)
            {
                audioManager.PlayCue("BossWarning");
            }
        }
        else if (!m.AutoStart && !m.LockBarriers.empty())
        {
            audioManager.PlayCue("BarrierLock");
        }

        ShowBanner(m.Title, m.Description, 3.8f);
        ENGINE_LOG_INFO("StageDirector", "Mission started: " + m.Title);
    }

    void StageDirector::Update(
        Engine::f32 deltaTimeSec,
        const CharacterLibrary& characterLibrary,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager,
        PlayerBase& playerBase)
    {
        if (!m_loaded) return;

        if (m_bannerTimer > 0.0f)
        {
            m_bannerTimer = std::max(0.0f, m_bannerTimer - deltaTimeSec);
        }

        UpdateTutorial(deltaTimeSec, world, audioManager, playerBase);

        const auto* player = CharacterBase::FindPlayer(world);
        if (!player || player->Combat.IsDead) return;

        const auto& pp = player->Transform.Position;

        for (std::size_t i = 0; i < m_missions.size(); ++i)
        {
            auto& m = m_missions[i];
            if (m.State == StageMissionState::Locked)
            {
                // Check Area Trigger Box
                if (std::abs(pp.X - m.TriggerCenter.X) <= m.TriggerHalfExtents.X &&
                    std::abs(pp.Y - m.TriggerCenter.Y) <= m.TriggerHalfExtents.Y &&
                    std::abs(pp.Z - m.TriggerCenter.Z) <= m.TriggerHalfExtents.Z)
                {
                    StartMission(i, characterLibrary, world, audioManager);
                }
            }
            else if (m.State == StageMissionState::Active)
            {
                Engine::u32 alive = 0;
                for (const auto& eid : m.SpawnedEnemyIds)
                {
                    const auto* ent = world.FindEntity(eid);
                    if (ent && ent->Active && !ent->Combat.IsDead)
                    {
                        ++alive;
                    }
                }
                if (alive == 0 && !m.SpawnedEnemyIds.empty())
                {
                    m.State = StageMissionState::Completed;
                    m_defeatedStageEnemies += static_cast<Engine::u32>(m.SpawnedEnemyIds.size());
                    for (const auto& bId : m.UnlockBarriersOnClear)
                    {
                        for (const auto& link : m_barriers)
                        {
                            if (link.BarrierId == bId)
                            {
                                m_unlockedBarrierEvents.push_back(UnlockedBarrierEvent{
                                    link.Position,
                                    link.RotationEuler,
                                    link.Size,
                                    link.Color
                                });
                            }
                        }
                        SetBarrierLocked(world, bId, false);
                    }
                    audioManager.PlayCue("BarrierUnlock");
                    ShowBanner("AREA CLEAR : " + m.Id, "エネルギーバリア解除！次のエリアへ進撃せよ", 3.5f);
                    ENGINE_LOG_INFO("StageDirector", "Mission completed & barriers unlocked: " + m.Id);
                }
            }
        }
    }

    bool StageDirector::GetNextLockedAreaWaypoint(System::Math::Vector3& outPos) const noexcept
    {
        if (!m_loaded || m_missions.empty() || IsTutorialActive()) return false;
        for (const auto& m : m_missions)
        {
            if (m.State == StageMissionState::Active)
            {
                return false;
            }
        }
        for (const auto& m : m_missions)
        {
            if (m.State == StageMissionState::Locked)
            {
                outPos = { m.TriggerCenter.X, m.TriggerCenter.Y + 2.4f, m.TriggerCenter.Z };
                return true;
            }
        }
        return false;
    }

    std::vector<UnlockedBarrierEvent> StageDirector::ConsumeUnlockedBarrierEvents() noexcept
    {
        std::vector<UnlockedBarrierEvent> out;
        out.swap(m_unlockedBarrierEvents);
        return out;
    }

    bool StageDirector::AreAllMissionsCompleted() const noexcept
    {
        if (!m_loaded || m_missions.empty()) return false;
        // Clear condition: defeating the final Dog boss encounter (AlphaCat & OmegaCat) clears the stage — nothing more, nothing less.
        return m_missions.back().State == StageMissionState::Completed;
    }
} // namespace Game