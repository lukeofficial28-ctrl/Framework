#include "Application/GameApplication.h"

#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"
#include "System/Core/Profiler.h"

#include <algorithm>
#include <vector>

namespace Game
{
    void GameApplication::EvaluateIdleAnimators(Engine::f32 deltaTimeSec, bool skipPlayer, bool skipEnemies)
    {
        struct AnimJobItem
        {
            Engine::Scene::EntityRecord* Entity = nullptr;
            const Engine::Rendering::GPUMesh* Mesh = nullptr;
        };
        std::vector<AnimJobItem> items;
        items.reserve(16);

        for (auto& entity : m_world.GetEntities())
        {
            if (!entity.Active || !entity.Animator.Enabled || !entity.MeshRenderer.Enabled)
            {
                continue;
            }
            if (skipPlayer && entity.Name == "PlayerCharacter")
            {
                continue;
            }
            if (skipEnemies && entity.EnemyAI.Enabled)
            {
                continue;
            }
            const auto* mesh = m_renderPipeline.GetMeshLibrary().GetOrLoad(entity.MeshRenderer.MeshAssetPath);
            if (!mesh || !mesh->GetSkeleton().HasBones())
            {
                continue;
            }
            items.push_back({ &entity, mesh });
        }

        auto evalOne = [&](std::size_t idx)
        {
            auto& item = items[idx];
            const auto* clip = item.Mesh->FindAnimationClip(item.Entity->Animator.ActiveClipName);
            item.Entity->Animator.AdvanceTime(deltaTimeSec, clip);
            item.Entity->Animator.EvaluatePose(item.Mesh->GetSkeleton(), clip);
        };

        if (items.size() >= 2 && System::Core::JobSystem::Instance().IsRunning())
        {
            System::Core::JobSystem::Instance().ParallelFor(items.size(), evalOne, 1, System::Core::JobPriority::High);
        }
        else
        {
            for (std::size_t i = 0; i < items.size(); ++i)
            {
                evalOne(i);
            }
        }
    }

    Engine::f32 GameApplication::UpdatePlayModeSimulation(
        Engine::f32 dt,
        const Engine::Animation::AnimationClipTimeline& activeTimeline)
    {
        const bool gameModalPaused = (m_isPauseMenuOpen || m_isSettingsMenuOpen) && m_gameFlowSystem.IsPlaying();

#if WITH_EDITOR
        const bool isPaused = m_editor.IsPaused() || gameModalPaused;
        const bool stepOneFrame = m_editor.ConsumeStepOneFrame() && !gameModalPaused;
        const bool ejectCam = m_editor.IsEjectCameraActive();
        const bool inTestLab = m_editor.IsInTestLab();
        const bool showDebugHitBoxes = inTestLab || m_isSingleEnemyTestMode || m_editor.IsDebugHitBoxesVisible();
        const Engine::f32 debugTimeScale = m_editor.GetDebugTimeScale();
        const bool godMode = m_editor.IsDebugGodModeEnabled();
        const bool singleEnemyTest = m_isSingleEnemyTestMode;
        const bool uiCapturesMouse = m_editor.WantsMouseCapture();
#else
        const bool isPaused = gameModalPaused;
        const bool stepOneFrame = false;
        const bool ejectCam = false;
        const bool inTestLab = false;
        const bool showDebugHitBoxes = false;
        const Engine::f32 debugTimeScale = 1.0f;
        const bool godMode = false;
        const bool singleEnemyTest = false;
        const bool uiCapturesMouse = m_uiRuntime.WantsMouseCapture();
#endif

        const Engine::f32 effectiveDt = (!isPaused) ? dt : (stepOneFrame ? (1.0f / 60.0f) : 0.0f);

        UpdatePlayCursorLock(isPaused, ejectCam);
        if (effectiveDt <= 0.0f)
        {
            return 0.0f;
        }

        m_gameFlowSystem.AdvanceTimer(effectiveDt);

        if (!m_isSettingsMenuOpen && !m_isPauseMenuOpen && !m_choreography.IsTitleWarping())
        {
            if (m_gameFlowSystem.GetState() != GameFlowState::Title)
            {
                const GameFlowAction shortcutAction = m_gameFlowSystem.PollKeyboardShortcut(
                    m_input, m_battleRecord.IsExStageUnlocked());
                if (shortcutAction != GameFlowAction::None)
                {
                    HandleGameFlowAction(shortcutAction);
                }
            }
        }

        if (m_gameFlowSystem.GetState() == GameFlowState::Title)
        {
            if (m_choreography.UpdateTitleWarp(effectiveDt, m_configManager.GetGameFlow(), m_meshPreloader.IsRunning()))
            {
                BeginGameSession();
                ENGINE_LOG_INFO("GameFlow", "Warp complete -> Entered GameScene.");
            }
            return effectiveDt;
        }

        m_choreography.UpdateSceneFadeIn(effectiveDt, m_configManager.GetGameFlow());
        const bool isActivelyPlaying = m_gameFlowSystem.IsPlaying();
        const Engine::f32 slowScale = std::min(
            m_player.GetJustDodgeTimeScale(),
            m_combatSystem.GetKillSlowTimeScale());
        const Engine::f32 simDt = m_gameFlowSystem.ComputeSimulationDeltaTime(effectiveDt) * slowScale * debugTimeScale;

        if (isActivelyPlaying)
        {
            m_battleRecord.Update(simDt);
        }

        if (godMode)
        {
            if (auto* playerEnt = CharacterBase::FindPlayer(m_world, m_configManager.GetEngine().PlayerEntityName))
            {
                playerEnt->Combat.InvincibleTimer = std::max(playerEnt->Combat.InvincibleTimer, 0.25f);
                if (playerEnt->Combat.CurrentHP < playerEnt->Combat.MaxHP)
                {
                    playerEnt->Combat.CurrentHP = playerEnt->Combat.MaxHP;
                }
                playerEnt->Combat.IsDead = false;
            }
        }

        const bool allowViewportInput = isActivelyPlaying && !ejectCam &&
            (m_input.IsCursorLocked() || !uiCapturesMouse);
        const Engine::Animation::AnimationClipTimeline* liveTimelinePtr = inTestLab ? &activeTimeline : nullptr;
        const auto& playerSlashTimeline = (activeTimeline.ClipName == "Player_Slash_01")
            ? activeTimeline
            : m_runtimeSlashTimeline;

        // CRITICAL ORDER: Update Player FIRST so frame-0 Dodge i-frames & evasive
        // displacement are active BEFORE CombatSystem evaluates enemy hitboxes!
        const auto vfxPasses = m_renderPipeline.GetVFXPasses();

        m_player.Update({
            m_input,
            simDt,
            effectiveDt,
            isActivelyPlaying && !ejectCam,
            allowViewportInput,
            allowViewportInput,
            ejectCam,
            showDebugHitBoxes,
            playerSlashTimeline,
            m_characterLibrary,
            m_actionLibrary,
            m_world,
            m_renderPipeline.GetMeshLibrary(),
            m_sceneCamera,
            vfxPasses,
            m_audio,
            m_combatSystem,
            m_enemyAISystem,
            &m_battleRecord
        });

        m_combatSystem.Update(simDt, effectiveDt, m_world, m_renderPipeline.GetMeshLibrary());

        const bool playerStruck = m_enemyAISystem.Update({
            simDt,
            m_world,
            m_renderPipeline.GetMeshLibrary(),
            m_sceneCamera,
            vfxPasses,
            m_audio,
            m_actionLibrary,
            m_combatSystem,
            liveTimelinePtr,
            showDebugHitBoxes,
            &m_battleRecord
        });

        if (playerStruck && isActivelyPlaying)
        {
            m_player.OnPlayerDamaged(m_world);
        }

        // Dispatch live combat post-process impulses (Phase 1 Combat Choreography)
        if (isActivelyPlaying)
        {
            if (m_player.ConsumeJustDodgeJuicePulse())
            {
                m_choreography.TriggerCombatJustDodge();
            }
            if (m_player.ConsumeFlashCounterJuicePulse())
            {
                m_choreography.TriggerCombatImpactSpike(true);
                m_choreography.TriggerCombatRadialBlur(0.72f);
            }
            if (m_player.ConsumeUltFinishJuicePulse())
            {
                m_choreography.TriggerCombatImpactSpike(true);
                m_choreography.TriggerCombatRadialBlur(0.85f);
            }
            PlayerBase::PlayerLightPulse lp{};
            if (m_player.ConsumePendingLightPulse(lp))
            {
                m_renderPipeline.AddTransientPointLight(lp.Position, lp.Radius, lp.Color, lp.Intensity, lp.DurationSec);
            }
            if (m_player.IsUltActive())
            {
                m_choreography.TriggerCombatRadialBlur(0.68f);
            }
            else if (m_player.IsPlunging())
            {
                m_choreography.TriggerCombatRadialBlur(0.56f);
            }
            else if (m_player.IsDashing())
            {
                m_choreography.TriggerCombatRadialBlur(0.42f);
            }
            else if (m_player.IsSprinting())
            {
                m_choreography.TriggerCombatRadialBlur(0.18f);
            }
            const auto juice = m_combatSystem.ConsumeJuiceSignals();
            if (juice.KillFinishBoss)       m_choreography.TriggerCombatKillFinish(true);
            else if (juice.KillFinishWave)  m_choreography.TriggerCombatKillFinish(false);
            if (juice.PlayerHitHeavy)       m_choreography.TriggerCombatPlayerHit(true);
            else if (juice.PlayerHitLight)  m_choreography.TriggerCombatPlayerHit(false);
            if (juice.ImpactHeavy)          m_choreography.TriggerCombatImpactSpike(true);
            else if (juice.ImpactLight)     m_choreography.TriggerCombatImpactSpike(false);
            if (juice.HasHitLight)
            {
                m_renderPipeline.AddTransientPointLight(
                    juice.HitLightPos, juice.HitLightRadius, juice.HitLightColor, juice.HitLightIntensity, 0.18f);
            }
            if (juice.HasKillBurst)
            {
                const System::Math::Vector3 kPos{ juice.KillBurstPos.X, juice.KillBurstPos.Y + 1.15f, juice.KillBurstPos.Z };
                m_renderPipeline.GetParticlePass().SpawnEffect(
                    "Assets/VFX/Hit_PlayerCounterBreak.json", kPos, { 0.0f, 1.0f, 0.0f },
                    juice.KillBurstIsBossOrWave ? 1.50f : 1.05f);
                m_renderPipeline.AddTransientPointLight(
                    kPos,
                    juice.KillBurstIsBossOrWave ? 15.0f : 9.5f,
                    juice.KillBurstIsBossOrWave ? System::Math::Vector3{ 1.00f, 0.78f, 0.28f } : System::Math::Vector3{ 0.22f, 0.88f, 1.00f },
                    juice.KillBurstIsBossOrWave ? 11.0f : 7.0f,
                    juice.KillBurstIsBossOrWave ? 0.42f : 0.26f);
                if (juice.KillBurstIsBossOrWave)
                {
                    // Razor-sharp crossed cyber-optical sever lines on final wave / boss kill
                    m_renderPipeline.GetSpatialRiftPass().SpawnRift(
                        kPos, { 0.86f, 0.38f, 0.32f }, 7.2f, 0.44f, 0.48f,
                        { 0.14f, 0.92f, 1.00f }, { 1.00f, 0.82f, 0.28f }, 2.65f, 0.08f);
                    m_renderPipeline.GetSpatialRiftPass().SpawnRift(
                        kPos, { -0.74f, 0.42f, 0.48f }, 5.8f, 0.36f, 0.40f,
                        { 1.00f, 0.82f, 0.28f }, { 0.94f, 0.99f, 1.00f }, 2.35f, -0.07f);
                }
                else
                {
                    // Crisp single optical sever line on standard enemy kill
                    m_renderPipeline.GetSpatialRiftPass().SpawnRift(
                        kPos, { 0.90f, 0.30f, 0.28f }, 4.2f, 0.28f, 0.26f,
                        { 0.16f, 0.92f, 1.00f }, { 0.94f, 0.99f, 1.00f }, 2.10f, 0.06f);
                }
            }
        }

        m_decoySystem.Update(simDt, m_world);
        EvaluateIdleAnimators(simDt, true, true);

        if (!inTestLab && !singleEnemyTest)
        {
            if (m_stageDirector.IsStageLoaded())
            {
#if WITH_EDITOR
                if (m_input.IsActionTriggered("WarpArea1", VK_F1))      m_stageDirector.TeleportPlayerToArea(1, m_world, m_sceneCamera);
                else if (m_input.IsActionTriggered("WarpArea2", VK_F2)) m_stageDirector.TeleportPlayerToArea(2, m_world, m_sceneCamera);
                else if (m_input.IsActionTriggered("WarpArea3", VK_F3)) m_stageDirector.TeleportPlayerToArea(3, m_world, m_sceneCamera);
                else if (m_input.IsActionTriggered("WarpArea4", VK_F4)) m_stageDirector.TeleportPlayerToArea(4, m_world, m_sceneCamera);
#endif

                m_stageDirector.Update(simDt, m_characterLibrary, m_world, m_audio, m_player);
                for (const auto& bEv : m_stageDirector.ConsumeUnlockedBarrierEvents())
                {
                    const Engine::f32 yaw = bEv.RotationEuler.Y;
                    const Engine::f32 halfW = std::max(1.5f, bEv.Size.X * 0.42f);
                    const Engine::f32 rx = std::cos(yaw) * halfW;
                    const Engine::f32 rz = -std::sin(yaw) * halfW;
                    const System::Math::Vector3 cPos{ bEv.Position.X, bEv.Position.Y + 1.4f, bEv.Position.Z };
                    const System::Math::Vector3 lPos{ cPos.X - rx, cPos.Y, cPos.Z - rz };
                    const System::Math::Vector3 rPos{ cPos.X + rx, cPos.Y, cPos.Z + rz };
                    m_renderPipeline.GetParticlePass().SpawnEffect("Assets/VFX/Hit_PlayerCounterBreak.json", cPos, { 0.0f, 1.0f, 0.0f }, 1.45f);
                    m_renderPipeline.GetParticlePass().SpawnEffect("Assets/VFX/Hit_PlayerCounterBreak.json", lPos, { 0.0f, 1.0f, 0.0f }, 1.05f);
                    m_renderPipeline.GetParticlePass().SpawnEffect("Assets/VFX/Hit_PlayerCounterBreak.json", rPos, { 0.0f, 1.0f, 0.0f }, 1.05f);
                    m_renderPipeline.GetArcBoltPass().SpawnBolt(lPos, rPos, { 0.24f, 0.92f, 1.00f }, 0.34f, 0.48f);
                    m_renderPipeline.GetArcBoltPass().SpawnBolt(
                        { lPos.X, lPos.Y + 1.4f, lPos.Z },
                        { rPos.X, rPos.Y + 1.4f, rPos.Z },
                        { 1.00f, 0.85f, 0.36f }, 0.24f, 0.42f);
                    m_renderPipeline.AddTransientPointLight(cPos, 15.0f, { 0.22f, 0.92f, 1.00f }, 6.0f, 0.65f);
                }
            }
            m_gameFlowSystem.CheckBattleOutcome(
                m_world,
                m_combatSystem,
                m_audio,
                m_stageDirector.IsStageLoaded(),
                m_stageDirector.AreAllMissionsCompleted());

            m_choreography.OnBattleOutcomeUpdated(
                m_gameFlowSystem.GetState(),
                m_isExStageSelected,
                m_isTutorialSelected,
                m_configManager,
                m_world,
                m_battleRecord,
                m_player.GetGameCamera());
        }

        return simDt;
    }

    void GameApplication::UpdateWorldVFXAndBarriers(Engine::f32 dt, Engine::f32 simDt, bool isPlayMode)
    {
        m_renderPipeline.SetTitleCoreMode(false);
        m_sceneCamera.UpdateShake(dt);

        Engine::f32 vfxDt = simDt;
        bool skipStageBarriers = false;
#if WITH_EDITOR
        if (!isPlayMode && m_editor.IsInVFXLab())
        {
            vfxDt = simDt * m_editor.GetVFXPreviewTimeScale();
        }
        skipStageBarriers = m_editor.IsInTestLab() || m_editor.IsInVFXLab();
#endif

        m_renderPipeline.GetParticlePass().Update(vfxDt);
        m_renderPipeline.GetTrailPass().Update(vfxDt);
        m_renderPipeline.GetGhostTrailPass().Update(simDt);
        m_renderPipeline.GetArcBoltPass().Update(simDt);
        m_renderPipeline.GetParticleFormationPass().Update(simDt);
        m_renderPipeline.GetGroundFissurePass().Update(simDt);
        m_renderPipeline.GetSpatialRiftPass().Update(simDt);
        m_renderPipeline.UpdateTransientLights(dt);
        m_world.UpdateTransforms();
        CharacterBase::SyncAttachedEntities(m_world, m_renderPipeline.GetMeshLibrary());

        if (m_stageDirector.IsStageLoaded() && !skipStageBarriers)
        {
            m_stageDirector.SubmitHexBarriers(m_world, m_renderPipeline.GetHexBarrierPass());
            const bool inTitleNow = isPlayMode && (m_gameFlowSystem.GetState() == GameFlowState::Title);
            if (!inTitleNow)
            {
                m_stageDirector.UpdateEnvironmentAtmosphere(
                    dt,
                    m_world,
                    m_sceneCamera,
                    m_renderPipeline.GetParticlePass(),
                    m_renderPipeline.GetArcBoltPass(),
                    &m_audio);
            }
        }

        const auto flowSt = m_gameFlowSystem.GetState();
        if (isPlayMode && (flowSt == GameFlowState::StageClear || flowSt == GameFlowState::GameOver))
        {
            m_choreography.UpdateResultOverlayPass(
                dt,
                static_cast<Engine::f32>(m_timer.GetTotalTime()),
                flowSt,
                m_gameFlowSystem.GetStateTimer(),
                m_battleRecord,
                m_configManager.GetVisualTheme(),
                m_configManager.GetGameFlow(),
                m_audio,
                m_renderPipeline);
        }
        else
        {
            m_renderPipeline.SetVoxelVortex({});
            m_renderPipeline.SetResultOverlay({});
            if (isPlayMode && flowSt == GameFlowState::Playing)
            {
                Engine::f32 hpRatio = 1.0f;
                if (const auto* p = CharacterBase::FindPlayer(m_world, m_configManager.GetEngine().PlayerEntityName);
                    p && p->Combat.MaxHP > 0.0f)
                {
                    hpRatio = std::clamp(p->Combat.CurrentHP / p->Combat.MaxHP, 0.0f, 1.0f);
                }
                m_choreography.UpdateCombatPostProcess(
                    dt, static_cast<Engine::f32>(m_timer.GetTotalTime()), hpRatio, m_renderPipeline);
                if (hpRatio > 0.0f && hpRatio <= 0.30f)
                {
                    m_lowHpPulseTimer -= dt;
                    if (m_lowHpPulseTimer <= 0.0f)
                    {
                        const Engine::f32 danger = std::clamp((0.30f - hpRatio) / 0.30f, 0.0f, 1.0f);
                        m_lowHpPulseTimer = 1.15f - danger * 0.35f;
                        m_audio.PlaySE("se_low_hp_pulse", 0.24f + danger * 0.14f, 0.96f + danger * 0.14f);
                    }
                }
                else
                {
                    m_lowHpPulseTimer = 0.25f;
                }
            }
            else
            {
                m_lowHpPulseTimer = 0.25f;
            }
        }
    }

    PlayHUDContext GameApplication::BuildPlayHUDContext(bool isPlayMode)
    {
        PlayHUDContext hudCtx{};
        hudCtx.DamagePopups = &m_combatSystem.GetDamagePopups();
        hudCtx.DamageDirIndicators = &m_combatSystem.GetDamageDirIndicators();
        hudCtx.PlayerCombatStateName = m_player.GetCombatStateName();
        hudCtx.LockedTargetId = m_player.GetLockedTargetId();
        hudCtx.ComboCount = m_combatSystem.GetPlayerComboCount();
        hudCtx.MaxCombo = m_combatSystem.GetMaxComboAchieved();
        hudCtx.ComboTimerRatio = m_combatSystem.GetComboTimerRatio();
        hudCtx.TotalTimeSec = static_cast<Engine::f32>(m_timer.GetTotalTime());
        hudCtx.FlowState = m_gameFlowSystem.GetState();

        bool inTestLabNow = false;
        bool debugForceEx = false;
#if WITH_EDITOR
        inTestLabNow = m_editor.IsInTestLab();
        debugForceEx = m_editor.IsDebugForceExUnlock();
#endif

        hudCtx.TotalEnemies = (!inTestLabNow && m_stageDirector.IsStageLoaded())
            ? m_stageDirector.GetTotalMissionEnemies()
            : m_combatSystem.GetTotalEnemyCount();
        hudCtx.DefeatedEnemies = (!inTestLabNow && m_stageDirector.IsStageLoaded())
            ? m_stageDirector.GetDefeatedMissionEnemies()
            : m_combatSystem.GetDefeatedEnemyCount();
        hudCtx.AliveEnemies = (hudCtx.TotalEnemies >= hudCtx.DefeatedEnemies)
            ? (hudCtx.TotalEnemies - hudCtx.DefeatedEnemies)
            : 0;
        hudCtx.BattleElapsedSeconds = m_combatSystem.GetBattleElapsedSeconds();
        hudCtx.FlowStateTimer = m_gameFlowSystem.GetStateTimer();
        hudCtx.MissionBannerTitle = (!inTestLabNow) ? m_stageDirector.GetActiveBannerTitle().c_str() : "";
        hudCtx.MissionBannerSubtitle = (!inTestLabNow) ? m_stageDirector.GetActiveBannerSubtitle().c_str() : "";
        hudCtx.MissionBannerTimer = (!inTestLabNow) ? m_stageDirector.GetBannerTimer() : 0.0f;
        hudCtx.HasNextAreaWaypoint = (!inTestLabNow && m_stageDirector.IsStageLoaded() && !m_isExStageSelected &&
            m_stageDirector.GetNextLockedAreaWaypoint(hudCtx.NextAreaWaypointPos));
        hudCtx.UltPoints = m_player.GetUltPoints();
        hudCtx.FlashCounterWindowRatio = m_player.GetFlashCounterWindowRatio();
        hudCtx.DodgeCharges = m_player.GetDodgeCharges();
        hudCtx.MaxDodgeCharges = m_player.GetMaxDodgeCharges();
        hudCtx.DodgeChargeRegenRatio = m_player.GetDodgeChargeRegenRatio();
        hudCtx.PlungeCooldownRemaining = m_player.GetPlungeCooldownRemaining();
        hudCtx.PlungeCooldownRatio = m_player.GetPlungeCooldownRatio();
        hudCtx.PoiseBreakDurationSec = std::max(0.1f, m_configManager.GetCombat().PoiseBreakDurationSec);
        if (const auto* wpn = m_player.GetEquippedWeapon())
        {
            hudCtx.EquippedWeaponId = wpn->GetWeaponId().c_str();
            hudCtx.EquippedWeaponName = wpn->GetDisplayName().c_str();
        }
        hudCtx.WeaponSwapFlashTimer = m_player.GetWeaponSwapFlashTimer();
#if WITH_EDITOR
        hudCtx.ShowEditorHintBadge = isPlayMode && !m_editor.IsEditorOverlayVisible();
        m_debugFlagsBanner.clear();
        if (m_editor.IsDebugGodModeEnabled())
        {
            m_debugFlagsBanner += "GOD";
        }
        if (m_editor.IsDebugHitBoxesVisible())
        {
            if (!m_debugFlagsBanner.empty()) m_debugFlagsBanner += " | ";
            m_debugFlagsBanner += "HITBOX";
        }
        if (m_editor.GetDebugTimeScale() < 0.99f)
        {
            if (!m_debugFlagsBanner.empty()) m_debugFlagsBanner += " | ";
            char spd[16]{};
            std::snprintf(spd, sizeof(spd), "%.2gx", m_editor.GetDebugTimeScale());
            m_debugFlagsBanner += spd;
        }
        hudCtx.ActiveDebugFlagsText = m_debugFlagsBanner.empty() ? nullptr : m_debugFlagsBanner.c_str();
#endif
        hudCtx.TutorialTitle = (!inTestLabNow && m_stageDirector.IsTutorialActive())
            ? m_stageDirector.GetTutorialTitle().c_str()
            : nullptr;
        hudCtx.TutorialSubtitle = (!inTestLabNow && m_stageDirector.IsTutorialActive())
            ? m_stageDirector.GetTutorialSubtitle().c_str()
            : nullptr;
        hudCtx.TutorialStepClearedFlash = (!inTestLabNow) && m_stageDirector.IsTutorialStepClearedFlash();
        hudCtx.TutorialStepIndex = (!inTestLabNow) ? m_stageDirector.GetTutorialStepIndex() : 0;
        hudCtx.TutorialTotalSteps = StageDirector::GetTutorialTotalSteps();
        hudCtx.TutorialComboProgress = (!inTestLabNow) ? m_stageDirector.GetTutorialComboProgress() : 0;
        hudCtx.TutorialSwappedSpeed = (!inTestLabNow) && m_stageDirector.GetTutorialSwappedSpeed();
        hudCtx.TutorialSwappedHeavy = (!inTestLabNow) && m_stageDirector.GetTutorialSwappedHeavy();
        hudCtx.TutorialJustDodgeDone = (!inTestLabNow) && m_stageDirector.GetTutorialJustDodgeDone();

        hudCtx.Language = m_userConfig.Data().Language;
        hudCtx.HUDScale = m_userConfig.Data().HUDScale;
        hudCtx.ShowControlHints = m_userConfig.Data().ShowControlHints;
        hudCtx.BattleRecord = &m_battleRecord;
        hudCtx.BattleRecordMutPtr = &m_battleRecord;
        hudCtx.IsTutorialCleared = m_battleRecord.IsTutorialCleared() || debugForceEx;
        hudCtx.IsTutorialStageActive = m_isTutorialSelected;
        hudCtx.IsExStageUnlocked = m_battleRecord.IsExStageUnlocked() || debugForceEx;
        hudCtx.IsExStageActive = m_isExStageSelected;
        hudCtx.IsPauseMenuOpen = m_isPauseMenuOpen;
        hudCtx.IsSettingsMenuOpen = m_isSettingsMenuOpen;
        hudCtx.IsPreloading = m_meshPreloader.IsRunning();
        hudCtx.PreloadProgress = m_meshPreloader.GetProgress();

        m_choreography.PopulateHUDContext(
            isPlayMode,
            m_gameFlowSystem.GetState(),
            m_gameFlowSystem.GetStateTimer(),
            m_configManager.GetGameFlow(),
            hudCtx);

        hudCtx.GameCameraPtr = &m_player.GetGameCamera();
        hudCtx.AudioPtr = &m_audio;
        hudCtx.PostProcessPtr = &m_renderPipeline.GetPostProcess();
        hudCtx.WindowPtr = &m_window;
        hudCtx.UserConfigPtr = &m_userConfig;
        hudCtx.PlayerControlsPtr = &m_playerControls;
        hudCtx.InputPtr = &m_input;
        hudCtx.AutoSwitchLockOnPtr = m_player.GetAutoSwitchLockOnPtr();
        return hudCtx;
    }

    void GameApplication::DrawUIFrame(Engine::f32 dt, bool isPlayMode, PlayHUDContext& hudCtx)
    {
        ENGINE_PROFILE_SCOPE("UI::Draw");
        m_uiRuntime.BeginFrame();

#if WITH_EDITOR
        m_editor.BeginFrame();
        m_editor.DrawUI(
            dt,
            m_timer.GetSmoothedFPS(),
            m_graphicsDevice,
            m_renderPipeline,
            m_sceneCamera,
            m_world,
            m_audio,
            m_masterData,
            m_characterLibrary,
            m_actionLibrary,
            m_enemyAISystem,
            m_playerControls,
            m_input,
            m_player,
            m_decoySystem,
            hudCtx);

        if (!(isPlayMode && m_gameFlowSystem.GetState() == GameFlowState::Title))
        {
            m_world.UpdateTransforms();
            CharacterBase::SyncAttachedEntities(m_world, m_renderPipeline.GetMeshLibrary());
        }
#else
        (void)dt;
        (void)isPlayMode;
        m_renderPipeline.ClearViewportRect();
        if (hudCtx.FlowState == GameFlowState::Playing ||
            hudCtx.FlowState == GameFlowState::StageClear ||
            hudCtx.FlowState == GameFlowState::GameOver)
        {
            GameHUDRenderer::DrawCombatHUD(m_sceneCamera, m_world, hudCtx);
        }
        GameHUDRenderer::DrawGameFlowOverlays(hudCtx, [this](GameFlowAction action)
        {
            HandleGameFlowAction(action);
        });
#endif
    }
} // namespace Game
