#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "Engine/Rendering/Passes/HoloRingPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game
{
    void EnemyAISystem::UpdateEnrageAndPoise(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::f32 deltaTimeSec,
        Engine::f32 battleElapsedSec,
        Engine::Scene::World& world,
        CombatSystem& combatSystem)
    {
        const auto& cfg = GetConfig();

        // Boss / Twin-Boss Enrage trigger
        if (!enemy.Combat.IsEnraged && enemy.Combat.MaxHP > 0.0f)
        {
            bool shouldEnrage = enemy.Combat.IsBoss && (enemy.Combat.CurrentHP <= enemy.Combat.MaxHP * cfg.EnrageHpRatio);
            if (!shouldEnrage && !enemy.Combat.PartnerEntityName.empty())
            {
                if (const auto* partner = world.FindEntityByName(enemy.Combat.PartnerEntityName))
                {
                    if (partner->Combat.IsDead)
                    {
                        shouldEnrage = true;
                    }
                }
            }
            if (shouldEnrage)
            {
                enemy.Combat.IsEnraged = true;
                if (enemy.EnemyAI.EnrageRoarDuration > 0.01f)
                {
                    enemy.EnemyAI.PendingEnrageRoar = true;
                }
                combatSystem.PushCalloutPopup(
                    { enemy.Transform.Position.X, enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight + 0.55f, enemy.Transform.Position.Z },
                    cfg.Callouts.Enraged, true);
            }
        }

        // Poise Break stun countdown & passive poise recovery
        if (enemy.Combat.IsPoiseBroken)
        {
            enemy.Combat.PoiseBreakTimer = std::max(0.0f, enemy.Combat.PoiseBreakTimer - deltaTimeSec);
            enemy.EnemyAI.IsAttacking = false;
            enemy.EnemyAI.HasSuperArmor = false;
            rtState.Phase = EnemyAttackPhase::None;
            const Engine::f32 breakPulse = 0.5f + 0.5f * std::sin(battleElapsedSec * 16.0f);
            enemy.MeshRenderer.EmissiveTint = cfg.PoiseBreakEmissiveTint;
            enemy.MeshRenderer.EmissiveMapIntensity = 2.5f + 4.5f * breakPulse;
            if (enemy.Combat.PoiseBreakTimer <= 0.0f)
            {
                enemy.Combat.IsPoiseBroken = false;
                enemy.Combat.CurrentPoise = enemy.Combat.MaxPoise;
                if (enemy.EnemyAI.ActionSetId == "Crab")
                {
                    combatSystem.PushCalloutPopup(
                        { enemy.Transform.Position.X, enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight + 0.45f, enemy.Transform.Position.Z },
                        "ARMOR RESTORED!", false);
                }
            }
        }
        else if (enemy.Combat.MaxPoise > 0.0f)
        {
            if (enemy.Combat.PoiseRecoverDelay > 0.0f)
            {
                enemy.Combat.PoiseRecoverDelay = std::max(0.0f, enemy.Combat.PoiseRecoverDelay - deltaTimeSec);
            }
            else if (enemy.Combat.CurrentPoise < enemy.Combat.MaxPoise)
            {
                // Armored Crab rapidly regenerates poise when pressure drops, demanding relentless heavy/counter offense!
                const Engine::f32 recovRate = (enemy.EnemyAI.ActionSetId == "Crab")
                    ? std::max(cfg.PoiseRecoverPerSec * 2.8f, 46.0f)
                    : cfg.PoiseRecoverPerSec;
                enemy.Combat.CurrentPoise = std::min(enemy.Combat.MaxPoise, enemy.Combat.CurrentPoise + recovRate * deltaTimeSec);
            }
        }

        if (enemy.Combat.IsEnraged && !enemy.Combat.IsPoiseBroken)
        {
            const Engine::f32 ragePulse = 0.5f + 0.5f * std::sin(battleElapsedSec * 7.5f);
            const bool isOmega = (enemy.EnemyAI.ActionSetId == "OmegaCat");
            enemy.MeshRenderer.EmissiveTint = isOmega
                ? System::Math::Vector3{ 0.35f, 0.48f, 1.00f }
                : cfg.EnrageEmissiveTint;
            enemy.MeshRenderer.EmissiveMapIntensity = 2.4f + 1.4f * ragePulse;
        }
        else if (!enemy.EnemyAI.IsAttacking && !enemy.Combat.IsPoiseBroken)
        {
            // Distinct twin-boss visual identity: AlphaCat (crimson speed) vs OmegaCat (azure heavy)
            if (enemy.EnemyAI.ActionSetId == "AlphaCat")
            {
                enemy.MeshRenderer.EmissiveTint = { 1.00f, 0.26f, 0.22f };
                enemy.MeshRenderer.EmissiveMapIntensity = 2.15f;
            }
            else if (enemy.EnemyAI.ActionSetId == "OmegaCat")
            {
                enemy.MeshRenderer.EmissiveTint = { 0.18f, 0.60f, 1.00f };
                enemy.MeshRenderer.EmissiveMapIntensity = 2.25f;
            }
        }
    }

    void EnemyAISystem::ApplyTelegraphGlow(
        Engine::Scene::EntityRecord& enemy,
        Engine::f32 progress,
        bool isUnblockable,
        Engine::f32 aiDt) const noexcept
    {
        const auto& cfg = GetConfig();
        const Engine::f32 holdThreshold = std::clamp(cfg.TelegraphHoldThreshold, 0.2f, 0.95f);
        const Engine::f32 minFreq = cfg.TelegraphMinFreq;
        const Engine::f32 maxFreq = std::max(minFreq + 1.0f, cfg.TelegraphMaxFreq);
        const Engine::f32 maxIntensity = cfg.TelegraphMaxIntensity;

        const System::Math::Vector3 baseCol = isUnblockable ? cfg.TelegraphUnblockableBaseColor : cfg.TelegraphNormalBaseColor;
        const System::Math::Vector3 peakCol = isUnblockable ? cfg.TelegraphUnblockablePeakColor : cfg.TelegraphNormalPeakColor;

        if (progress < holdThreshold)
        {
            const Engine::f32 p = std::clamp(progress / holdThreshold, 0.0f, 1.0f);
            const Engine::f32 freq = minFreq + (maxFreq - minFreq) * (p * p);
            constexpr Engine::f32 kTwoPi = 2.0f * std::numbers::pi_v<Engine::f32>;
            enemy.EnemyAI.TelegraphBlinkPhase = std::fmod(enemy.EnemyAI.TelegraphBlinkPhase + kTwoPi * freq * aiDt, kTwoPi);
            const Engine::f32 s = std::sin(enemy.EnemyAI.TelegraphBlinkPhase);
            const Engine::f32 pulse = (s > 0.0f) ? (s * s) : 0.0f;
            const Engine::f32 heat = (p > 0.45f) ? std::pow((p - 0.45f) / 0.55f, 1.6f) * 0.35f : 0.0f;
            const Engine::f32 intensity = (heat + pulse * (0.45f + p * 0.55f)) * maxIntensity;
            enemy.MeshRenderer.EmissiveTint = {
                baseCol.X + (peakCol.X - baseCol.X) * p,
                baseCol.Y + (peakCol.Y - baseCol.Y) * p,
                baseCol.Z + (peakCol.Z - baseCol.Z) * p
            };
            enemy.MeshRenderer.EmissiveMapIntensity = 1.6f + intensity;
        }
        else
        {
            enemy.EnemyAI.TelegraphBlinkPhase = 0.0f;
            const Engine::f32 holdRatio = std::clamp((progress - holdThreshold) / (1.0f - holdThreshold), 0.0f, 1.0f);
            const Engine::f32 w = 0.30f + holdRatio * 0.50f;
            enemy.MeshRenderer.EmissiveTint = {
                peakCol.X + (1.0f - peakCol.X) * w,
                peakCol.Y + (1.0f - peakCol.Y) * w,
                peakCol.Z + (1.0f - peakCol.Z) * w
            };
            enemy.MeshRenderer.EmissiveMapIntensity = maxIntensity * (1.05f + holdRatio * 0.45f);
        }
    }

    void EnemyAISystem::UpdateAttackingTelegraph(
        Engine::Scene::EntityRecord& enemy,
        const EnemyRuntimeState& rtState,
        const Engine::Rendering::GPUMesh& enemyMesh,
        const Engine::Scene::EntityRecord& player,
        Engine::f32 dx,
        Engine::f32 dz,
        Engine::f32 aiDt,
        bool showDebugHitBoxes,
        Engine::Rendering::DebugPass& DebugPass) const
    {
        const auto& cfg = GetConfig();

        Engine::f32 firstHitSec = 0.0f;
        Engine::i32 minHitFrame = -1;
        for (const auto& ev : rtState.CurrentAction.Timeline.Events)
        {
            if (ev.Type == Engine::Animation::NotifyTrackType::HitBox)
            {
                if (minHitFrame < 0 || ev.StartFrame < minHitFrame) minHitFrame = ev.StartFrame;
            }
        }
        if (minHitFrame > 0)
        {
            const Engine::f32 fps = static_cast<Engine::f32>(std::max<Engine::i32>(1, rtState.CurrentAction.Timeline.FrameRate));
            const Engine::f32 spd = std::max(0.2f, rtState.CurrentAction.PlaybackSpeed);
            firstHitSec = (static_cast<Engine::f32>(minHitFrame) / fps) / spd;
        }
        const Engine::f32 totalTelegraphDur = std::max(0.05f, rtState.CurrentAction.WindupDuration + firstHitSec);

        if (rtState.Phase == EnemyAttackPhase::Windup && !player.Combat.IsDead)
        {
            const Engine::f32 trackStopAt = std::max(0.0f, rtState.PhaseDuration - std::max(0.0f, rtState.CurrentAction.WindupTrackingLockSec));
            if (rtState.PhaseDuration <= 0.0f || rtState.PhaseTimer < trackStopAt)
            {
                CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), cfg.TurnSpeedWindup, aiDt);
            }

            const Engine::f32 progress = std::clamp(rtState.PhaseTimer / totalTelegraphDur, 0.0f, 1.0f);
            ApplyTelegraphGlow(enemy, progress, enemy.EnemyAI.CurrentAttackUnblockable, aiDt);

            if (showDebugHitBoxes)
            {
                const System::Math::Vector4 previewCol = enemy.EnemyAI.CurrentAttackUnblockable
                    ? System::Math::Vector4{ 1.0f, 0.16f, 0.42f, 0.55f }
                    : System::Math::Vector4{ 1.0f, 0.78f, 0.16f, 0.48f };
                for (const auto& ev : rtState.CurrentAction.Timeline.Events)
                {
                    if (ev.Type != Engine::Animation::NotifyTrackType::HitBox) continue;
                    CharacterBase::DebugDrawHitBoxEvent(DebugPass, enemy, enemyMesh.GetSkeleton(), ev.HitBox, previewCol, 16);
                    break;
                }
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Active && firstHitSec > 0.01f && rtState.PhaseTimer < firstHitSec)
        {
            const Engine::f32 progress = std::clamp((rtState.CurrentAction.WindupDuration + rtState.PhaseTimer) / totalTelegraphDur, 0.0f, 1.0f);
            ApplyTelegraphGlow(enemy, progress, enemy.EnemyAI.CurrentAttackUnblockable, aiDt);
        }
        else if (rtState.Phase == EnemyAttackPhase::Recovery)
        {
            // Clear visual contrast for vulnerable Recovery (Rear_Gap) window: cool dimmed glow signals COUNTER opportunity
            enemy.MeshRenderer.EmissiveTint = { 0.32f, 0.78f, 1.00f };
            enemy.MeshRenderer.EmissiveMapIntensity = 0.85f;
        }
    }

    bool EnemyAISystem::AdvanceAttackStateMachine(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        const Engine::Rendering::GPUMesh& enemyMesh,
        const std::string& idleClipName,
        bool clipFinished,
        Engine::f32 aiDt,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::DebugPass& DebugPass,
        Engine::Audio::AudioManager& audioManager,
        CombatSystem& combatSystem,
        bool showDebugHitBoxes,
        BattleRecordSystem* battleRecord)
    {
        const auto& cfg = GetConfig();
        bool playerWasStruck = false;
        rtState.PhaseTimer += aiDt;

        if (rtState.Phase == EnemyAttackPhase::Windup)
        {
            // Fire a crisp metallic peak-omen glint & 3D chime right before strike release (readable purely from enemy body + audio)
            Engine::f32 firstHitSec = 0.0f;
            Engine::i32 minHitFrame = -1;
            for (const auto& ev : rtState.CurrentAction.Timeline.Events)
            {
                if (ev.Type == Engine::Animation::NotifyTrackType::HitBox)
                {
                    if (minHitFrame < 0 || ev.StartFrame < minHitFrame) minHitFrame = ev.StartFrame;
                }
            }
            if (minHitFrame > 0)
            {
                const Engine::f32 fps = static_cast<Engine::f32>(std::max<Engine::i32>(1, rtState.CurrentAction.Timeline.FrameRate));
                const Engine::f32 spd = std::max(0.2f, rtState.CurrentAction.PlaybackSpeed);
                firstHitSec = (static_cast<Engine::f32>(minHitFrame) / fps) / spd;
            }
            const Engine::f32 timeToImpact = std::max(0.0f, (rtState.PhaseDuration - rtState.PhaseTimer) + firstHitSec);
            if (!rtState.PeakWarningFired && timeToImpact <= 0.30f)
            {
                rtState.PeakWarningFired = true;
                enemy.Combat.HitFlashTimer = std::max(enemy.Combat.HitFlashTimer, 0.12f);
                const System::Math::Vector3 glintPos{
                    enemy.Transform.Position.X,
                    enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight * 0.84f,
                    enemy.Transform.Position.Z
                };
                ParticlePass.SpawnEffect(
                    cfg.VfxPlayerCounterBreak,
                    glintPos,
                    { 0.0f, 1.0f, 0.0f },
                    enemy.EnemyAI.CurrentAttackUnblockable ? 1.02f : 0.72f);
                combatSystem.PushOmenGlintLight(glintPos, enemy.EnemyAI.CurrentAttackUnblockable);
                audioManager.PlayCue3D("EnemyWarning", enemy.Transform.Position,
                    enemy.EnemyAI.CurrentAttackUnblockable ? 1.05f : 0.72f,
                    enemy.EnemyAI.CurrentAttackUnblockable ? 1.12f : 0.96f);
            }

            if (rtState.PhaseTimer >= rtState.PhaseDuration)
            {
                rtState.Phase = EnemyAttackPhase::Active;
                rtState.PhaseTimer = 0.0f;
                rtState.NotifySystem.ResetState();
                enemy.EnemyAI.HasSuperArmor = rtState.CurrentAction.SuperArmor;
                const std::string activeClip = (enemyMesh.FindAnimationClip(rtState.CurrentAction.ClipName) != nullptr)
                    ? rtState.CurrentAction.ClipName
                    : CharacterBase::ResolveClipName(&enemyMesh, { "Attack_1", "Enemy_Attack_01" });
                enemy.Animator.CrossFadeTo(activeClip, 0.12f, false, 0.0f);
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Active)
        {
            const auto& attackTimeline = rtState.CurrentAction.Timeline;
            const Engine::f32 timelineFps = static_cast<Engine::f32>(std::max<Engine::i32>(1, attackTimeline.FrameRate));
            const Engine::f32 curFrame = enemy.Animator.GetCurrentFrame(timelineFps);

            // If HitBox starts late in Active clip (e.g. Crab_Stamp / Omega_Slam), fire peak omen glint right before impact
            if (!rtState.PeakWarningFired)
            {
                Engine::i32 minHitFrame = -1;
                for (const auto& ev : attackTimeline.Events)
                {
                    if (ev.Type == Engine::Animation::NotifyTrackType::HitBox)
                    {
                        if (minHitFrame < 0 || ev.StartFrame < minHitFrame) minHitFrame = ev.StartFrame;
                    }
                }
                if (minHitFrame > 0)
                {
                    const Engine::f32 spd = std::max(0.2f, rtState.CurrentAction.PlaybackSpeed);
                    const Engine::f32 firstHitSec = (static_cast<Engine::f32>(minHitFrame) / timelineFps) / spd;
                    const Engine::f32 remainToHit = firstHitSec - rtState.PhaseTimer;
                    if (remainToHit <= 0.30f && remainToHit >= -0.05f)
                    {
                        rtState.PeakWarningFired = true;
                        enemy.Combat.HitFlashTimer = std::max(enemy.Combat.HitFlashTimer, 0.12f);
                        const System::Math::Vector3 glintPos{
                            enemy.Transform.Position.X,
                            enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight * 0.84f,
                            enemy.Transform.Position.Z
                        };
                        ParticlePass.SpawnEffect(
                            cfg.VfxPlayerCounterBreak,
                            glintPos,
                            { 0.0f, 1.0f, 0.0f },
                            enemy.EnemyAI.CurrentAttackUnblockable ? 1.02f : 0.72f);
                        combatSystem.PushOmenGlintLight(glintPos, enemy.EnemyAI.CurrentAttackUnblockable);
                        audioManager.PlayCue3D("EnemyWarning", enemy.Transform.Position,
                            enemy.EnemyAI.CurrentAttackUnblockable ? 1.05f : 0.72f,
                            enemy.EnemyAI.CurrentAttackUnblockable ? 1.12f : 0.96f);
                    }
                }
            }

            // Step lunge during active frames
            const auto& ph = attackTimeline.Phases;
            if (ph.StepSpeed > 0.01f &&
                curFrame >= static_cast<Engine::f32>(ph.StepStartFrame) &&
                curFrame <= static_cast<Engine::f32>(ph.StepEndFrame))
            {
                const auto fwd = enemy.Transform.GetForward();
                CharacterBase::MoveHorizontalWithCollision(world, enemy, fwd.X, fwd.Z, ph.StepSpeed, aiDt);
            }

            world.UpdateTransforms();
            rtState.NotifySystem.UpdateRuntimeNotifies(
                attackTimeline, enemyMesh.GetSkeleton(), enemy.Animator, enemy.Transform.WorldMatrix, curFrame);

            for (const auto& aud : rtState.NotifySystem.GetTriggeredAudioThisFrame())
            {
                const bool isDedicatedEnemySe = (aud.AssetPath.rfind("se_enemy_", 0) == 0);
                audioManager.PlaySE3D(aud.AssetPath, enemy.Transform.Position, aud.Volume, isDedicatedEnemySe ? 1.0f : 0.85f);
            }
            for (const auto& vfx : rtState.NotifySystem.GetTriggeredVFXThisFrame())
            {
                if (!vfx.AssetPath.empty())
                {
                    ParticlePass.SpawnEffect(vfx.AssetPath, vfx.WorldPosition);
                }
            }
            if (showDebugHitBoxes)
            {
                for (const auto& hb : rtState.NotifySystem.GetActiveRuntimeHitBoxes())
                {
                    const System::Math::Vector4 enemyRed = hb.IsUnblockable
                        ? System::Math::Vector4{ 1.0f, 0.08f, 0.25f, 0.98f }
                        : System::Math::Vector4{ 1.0f, 0.35f, 0.10f, 0.92f };
                    CharacterBase::DebugDrawHitBoxVolume(DebugPass, hb, enemyRed, 16);
                }
            }

            if (combatSystem.ProcessAttackerHitBoxes(
                    enemy, enemy.EnemyAI.AttackSwingId,
                    rtState.NotifySystem.GetActiveRuntimeHitBoxes(),
                    world, camera, ParticlePass, audioManager, nullptr, 1.0f, battleRecord))
            {
                playerWasStruck = true;
            }

            if (clipFinished)
            {
                enemy.EnemyAI.HasSuperArmor = false;
                rtState.NotifySystem.ResetState();
                const bool hasRecovClip = !rtState.CurrentAction.RecoveryClipName.empty() &&
                                          enemyMesh.FindAnimationClip(rtState.CurrentAction.RecoveryClipName) != nullptr;
                if (rtState.CurrentAction.RecoveryDuration > 0.05f && hasRecovClip)
                {
                    rtState.Phase = EnemyAttackPhase::Recovery;
                    rtState.PhaseTimer = 0.0f;
                    rtState.PhaseDuration = rtState.CurrentAction.RecoveryDuration;
                    enemy.Animator.CrossFadeTo(rtState.CurrentAction.RecoveryClipName, 0.16f, true, 0.0f);
                }
                else
                {
                    enemy.EnemyAI.IsAttacking = false;
                    rtState.Phase = EnemyAttackPhase::None;
                    enemy.EnemyAI.CooldownTimer = std::max(cfg.MinAttackCooldownSec, rtState.CurrentAction.Cooldown);
                    if (!idleClipName.empty()) enemy.Animator.CrossFadeTo(idleClipName, 0.15f, true, 0.0f);
                }
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Recovery)
        {
            if (rtState.PhaseTimer >= rtState.PhaseDuration)
            {
                enemy.EnemyAI.IsAttacking = false;
                enemy.EnemyAI.HasSuperArmor = false;
                rtState.Phase = EnemyAttackPhase::None;
                enemy.EnemyAI.CooldownTimer = std::max(cfg.MinAttackCooldownSec, rtState.CurrentAction.Cooldown);
                if (!idleClipName.empty()) enemy.Animator.CrossFadeTo(idleClipName, 0.16f, true, 0.0f);
            }
        }

        return playerWasStruck;
    }

    void EnemyAISystem::MirrorPhaseToComponent(
        Engine::Scene::EntityRecord& enemy,
        const EnemyRuntimeState& rtState) noexcept
    {
        if (!enemy.EnemyAI.IsAttacking || !rtState.HasCustomAction)
        {
            enemy.EnemyAI.CurrentAttackPhase = 0;
            enemy.EnemyAI.CurrentPhaseRatio = 0.0f;
            enemy.EnemyAI.CurrentAttackUnblockable = false;
            return;
        }

        enemy.EnemyAI.CurrentAttackPhase = static_cast<Engine::u8>(rtState.Phase);
        if (rtState.Phase == EnemyAttackPhase::Windup || rtState.Phase == EnemyAttackPhase::Recovery)
        {
            enemy.EnemyAI.CurrentPhaseRatio = (rtState.PhaseDuration > 0.01f)
                ? std::clamp(rtState.PhaseTimer / rtState.PhaseDuration, 0.0f, 1.0f)
                : 1.0f;
        }
        else if (rtState.Phase == EnemyAttackPhase::Active)
        {
            const Engine::f32 totalF = static_cast<Engine::f32>(std::max<Engine::i32>(1, rtState.CurrentAction.Timeline.TotalFrames));
            const Engine::f32 fps = static_cast<Engine::f32>(std::max<Engine::i32>(1, rtState.CurrentAction.Timeline.FrameRate));
            enemy.EnemyAI.CurrentPhaseRatio = std::clamp(enemy.Animator.GetCurrentFrame(fps) / totalF, 0.0f, 1.0f);
        }
    }
} // namespace Game