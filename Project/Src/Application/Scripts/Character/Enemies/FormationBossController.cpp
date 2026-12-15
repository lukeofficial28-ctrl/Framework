#include "Application/Scripts/Character/Enemies/FormationBossController.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "Engine/Rendering/Passes/HoloRingPass.h"
#include "Engine/Rendering/Passes/ParticleFormationPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game
{
    namespace
    {
        Engine::f32 HashFloat(Engine::i32 n) noexcept
        {
            const Engine::f32 x = std::sin(static_cast<Engine::f32>(n) * 127.1f + 311.7f) * 43758.5453f;
            return x - std::floor(x);
        }

        System::Math::Vector3 LerpVec3(
            const System::Math::Vector3& a,
            const System::Math::Vector3& b,
            Engine::f32 t) noexcept
        {
            return {
                a.X + (b.X - a.X) * t,
                a.Y + (b.Y - a.Y) * t,
                a.Z + (b.Z - a.Z) * t
            };
        }
    } // namespace

    void FormationBossController::OnShieldBroken(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::Rendering::SceneCamera& /*camera*/)
    {
        auto& fr = rtState.Formation;
        rtState.Phase = EnemyAttackPhase::None;
        fr.FallVelocityY = 0.0f;
        fr.FallenLanded = false;
        fr.ActiveHitCenters.clear();
        rtState.NotifySystem.ResetState();

        const auto& fm = GetConfig().Formation;
        const System::Math::Vector3 corePos = enemy.Transform.Position;
        const System::Math::Vector3 groundPos{ corePos.X, fr.GroundY, corePos.Z };

        if (m_fissurePass)
        {
            m_fissurePass->SpawnFissure(groundPos, 7.6f, 2.4f, fm.ShieldBreakCyanA, fm.ShieldBreakCyanB, 3.0f);
        }
        if (m_arcBoltPass)
        {
            constexpr Engine::f32 kTwoPi = 2.0f * std::numbers::pi_v<Engine::f32>;
            for (Engine::u32 k = 0; k < 5u; ++k)
            {
                const Engine::f32 ang = static_cast<Engine::f32>(k) * (kTwoPi / 5.0f);
                const System::Math::Vector3 rimPt{
                    groundPos.X + std::cos(ang) * 6.8f,
                    groundPos.Y + 0.35f,
                    groundPos.Z + std::sin(ang) * 6.8f
                };
                m_arcBoltPass->SpawnBolt(corePos, rimPt, fm.ShieldBreakCyanA, 0.65f, 0.50f);
            }
        }
    }

    void FormationBossController::OnDefeated(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::Rendering::SceneCamera& camera)
    {
        if (!enemy.Combat.CubeDisintegrationOnDeath)
        {
            return;
        }
        auto& fr = rtState.Formation;
        if (fr.DeathDisintegrationFired)
        {
            return;
        }
        fr.DeathDisintegrationFired = true;
        enemy.Combat.WeakPointActive = false;

        const auto& fm = GetConfig().Formation;
        if (m_formationPass)
        {
            m_formationPass->SpawnCubeDisintegration(
                enemy.Transform.Position,
                2.35f,
                1.65f,
                fm.ImpactRedHot,
                fm.ShieldBreakCyanA,
                fm.ImpactGoldHot);
        }
        camera.AddShake(fm.ShakeDeathDisintegration.Amplitude, fm.ShakeDeathDisintegration.Duration);
    }

    void FormationBossController::UpdateEnrageAndBodyPhysics(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::f32 dt,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Audio::AudioManager& audioManager,
        CombatSystem& combatSystem)
    {
        constexpr Engine::f32 kTwoPi = 2.0f * std::numbers::pi_v<Engine::f32>;
        const auto& cfg = GetConfig();
        const auto& fm = cfg.Formation;
        auto& fr = rtState.Formation;

        if (!enemy.Combat.IsEnraged && enemy.Combat.MaxHP > 0.0f &&
            enemy.Combat.IsBoss && enemy.Combat.CurrentHP <= enemy.Combat.MaxHP * cfg.EnrageHpRatio)
        {
            enemy.Combat.IsEnraged = true;
            combatSystem.PushCalloutPopup(
                { enemy.Transform.Position.X, enemy.Transform.Position.Y + 1.8f, enemy.Transform.Position.Z },
                cfg.Callouts.Enraged, true);
        }

        if (enemy.Combat.IsEnraged && !fr.WasEnragedFxFired)
        {
            fr.WasEnragedFxFired = true;
            const System::Math::Vector3 corePos = enemy.Transform.Position;
            const System::Math::Vector3 groundPos{ corePos.X, fr.GroundY, corePos.Z };
            if (m_fissurePass)
            {
                m_fissurePass->SpawnFissure(groundPos, 9.6f, 2.8f, fm.ImpactRedCore, fm.ShieldBreakCyanA, 3.2f);
            }
            if (m_arcBoltPass)
            {
                for (Engine::u32 k = 0; k < 6u; ++k)
                {
                    const Engine::f32 ang = static_cast<Engine::f32>(k) * (kTwoPi / 6.0f) + 0.3f;
                    const System::Math::Vector3 rimPt{
                        groundPos.X + std::cos(ang) * 9.0f,
                        groundPos.Y + 0.40f,
                        groundPos.Z + std::sin(ang) * 9.0f
                    };
                    m_arcBoltPass->SpawnBolt(corePos, rimPt, fm.ImpactRedCore, 0.72f, 0.62f);
                }
            }
            ParticlePass.SpawnEffect(cfg.VfxPlayerUltLightning, corePos, { 0.0f, 1.0f, 0.0f }, 1.65f);
            camera.AddShake(fm.ShakeEnrage.Amplitude, fm.ShakeEnrage.Duration);
            audioManager.PlayCue(cfg.AudioCues.BossHeavyImpact);
        }

        // Shield-broken gravity fall-down OR stationary hover
        if (enemy.Combat.IsShieldBroken)
        {
            enemy.Combat.WeakPointActive = false;
            enemy.Combat.ShieldBrokenTimer += dt;
            enemy.Combat.PoiseBreakTimer = std::max(0.0f, enemy.Combat.ShieldBrokenDuration - enemy.Combat.ShieldBrokenTimer);

            const Engine::f32 floorY = fr.GroundY + fm.FallenFloorOffset;
            if (enemy.Transform.Position.Y > floorY || fr.FallVelocityY > 0.0f)
            {
                fr.FallVelocityY -= fm.FallenGravity * dt;
                enemy.Transform.Position.Y += fr.FallVelocityY * dt;
                if (enemy.Transform.Position.Y <= floorY)
                {
                    enemy.Transform.Position.Y = floorY;
                    if (!fr.FallenLanded)
                    {
                        fr.FallenLanded = true;
                        const System::Math::Vector3 crashPos{ enemy.Transform.Position.X, fr.GroundY, enemy.Transform.Position.Z };
                        if (m_fissurePass)
                        {
                            m_fissurePass->SpawnFissure(crashPos, 5.2f, 1.8f, fm.ShieldBreakCyanA, fm.ShieldBreakCyanB, 2.6f);
                        }
                        camera.AddShake(fm.ShakeFallenLand.Amplitude, fm.ShakeFallenLand.Duration);
                    }
                    fr.FallVelocityY = (std::abs(fr.FallVelocityY) > fm.FallenBounceThreshold)
                        ? (-fr.FallVelocityY * fm.FallenBounceDamping)
                        : 0.0f;
                }
                enemy.Transform.Dirty = true;
            }
            else if (enemy.Transform.Position.Y < floorY)
            {
                enemy.Transform.Position.Y = floorY;
                enemy.Transform.Dirty = true;
            }

            const Engine::f32 dmgTakenWhileFallen = enemy.Combat.ShieldBrokenStartHP - enemy.Combat.CurrentHP;
            if (enemy.Combat.ShieldBrokenTimer >= enemy.Combat.ShieldBrokenDuration ||
                (enemy.Combat.ShieldBrokenDamageCap > 0.0f && dmgTakenWhileFallen >= enemy.Combat.ShieldBrokenDamageCap))
            {
                enemy.Combat.IsShieldBroken = false;
                enemy.Combat.IsPoiseBroken = false;
                enemy.Combat.CurrentShieldHP = enemy.Combat.GetActiveMaxShieldHP();
                enemy.Combat.CurrentPoise = enemy.Combat.MaxPoise;
                enemy.EnemyAI.CooldownTimer = fm.ShieldRecoveryCooldownSec;

                const System::Math::Vector3 crashPos{ enemy.Transform.Position.X, fr.GroundY, enemy.Transform.Position.Z };
                if (m_fissurePass)
                {
                    m_fissurePass->SpawnFissure(crashPos, 5.6f, 1.5f, fm.ShieldBreakCyanA, fm.ShieldBreakCyanB, 2.4f);
                }
                ParticlePass.SpawnEffect(cfg.VfxPlayerCounterBreak, enemy.Transform.Position, { 0.0f, 1.0f, 0.0f }, 1.15f);
            }
        }
        else if (enemy.EnemyAI.HoverStationary)
        {
            const Engine::f32 targetY = fr.GroundY + enemy.EnemyAI.HoverHeight +
                std::sin(fr.VisualTimer * enemy.EnemyAI.HoverBobSpeed) * enemy.EnemyAI.HoverBobAmplitude;
            enemy.Transform.Position.X = enemy.Combat.SpawnPosition.X;
            enemy.Transform.Position.Z = enemy.Combat.SpawnPosition.Z;
            enemy.Transform.Position.Y += (targetY - enemy.Transform.Position.Y) * std::min(1.0f, dt * 4.0f);
            enemy.Transform.Dirty = true;
        }
    }

    bool FormationBossController::UpdateFormationAttack(
        Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::Scene::EntityRecord& player,
        Engine::f32 dt,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::DebugPass& DebugPass,
        Engine::Audio::AudioManager& audioManager,
        CombatSystem& combatSystem,
        BattleRecordSystem* battleRecord,
        bool showDebugHitBoxes)
    {
        constexpr Engine::f32 kPi = std::numbers::pi_v<Engine::f32>;
        constexpr Engine::f32 kTwoPi = 2.0f * kPi;
        const auto& cfg = GetConfig();
        const auto& fm = cfg.Formation;
        auto& fr = rtState.Formation;

        bool playerWasStruck = false;
        const System::Math::Vector3 corePos = enemy.Transform.Position;

        auto refreshAxes = [&](const System::Math::Vector3& targetGround)
        {
            Engine::f32 fx = targetGround.X - corePos.X;
            Engine::f32 fz = targetGround.Z - corePos.Z;
            const Engine::f32 len = std::sqrt(fx * fx + fz * fz);
            if (len > 1e-3f) { fx /= len; fz /= len; }
            else { fx = 0.0f; fz = 1.0f; }
            fr.AttackForwardDir = { fx, 0.0f, fz };
            fr.AttackRightDir = { fz, 0.0f, -fx };
        };

        auto triggerJustDodgeFlash = [&]()
        {
            fr.JustDodgeFlashFired = true;
            fr.FlashPulseTimer = fm.FlashPulseDurationSec;
            audioManager.PlaySE(cfg.AudioCues.JustDodgeWarningSE, 0.65f, 1.45f);
        };

        const auto& fDesc = rtState.CurrentAction.FormationAttack;
        const Engine::f32 baseWindupDur = std::max(0.05f, rtState.CurrentAction.WindupDuration);
        const Engine::f32 windupDur = (rtState.Phase == EnemyAttackPhase::Windup && rtState.PhaseDuration > 0.05f)
            ? rtState.PhaseDuration
            : baseWindupDur;
        const Engine::f32 activeDur = std::max(0.10f, fDesc.ActiveDurationSec);
        const Engine::f32 baseRecovDur = std::max(0.20f, rtState.CurrentAction.RecoveryDuration);
        const Engine::f32 recovDur = (rtState.Phase == EnemyAttackPhase::Recovery && rtState.PhaseDuration > 0.20f)
            ? rtState.PhaseDuration
            : baseRecovDur;

        rtState.PhaseTimer += dt;
        if (rtState.Phase == EnemyAttackPhase::Windup && rtState.PhaseTimer >= windupDur)
        {
            rtState.Phase = EnemyAttackPhase::Active;
            rtState.PhaseTimer = 0.0f;
            rtState.PhaseDuration = activeDur;
            fr.WasActiveImpactFired = false;
        }
        else if (rtState.Phase == EnemyAttackPhase::Active && rtState.PhaseTimer >= activeDur)
        {
            // Phase 2 (<50% HP / Enraged): chain into a crisp 2nd follow-up strike with readable windup,
            // followed by an extended particle-weakpoint Recovery punish window!
            const bool canChainPhase2 =
                enemy.Combat.IsEnraged &&
                !fr.ChainFollowupUsed &&
                !player.Combat.IsDead &&
                fDesc.Trajectory != Engine::Animation::FormationTrajectory::MultiStrike &&
                fDesc.Trajectory != Engine::Animation::FormationTrajectory::MeteorDrop &&
                HashFloat(static_cast<Engine::i32>(enemy.EnemyAI.AttackSwingId * 13u + 7u)) < 0.58f;

            if (canChainPhase2)
            {
                fr.ChainFollowupUsed = true;
                fr.IsChainSecondHit = true;
                rtState.Phase = EnemyAttackPhase::Windup;
                rtState.PhaseTimer = 0.0f;
                rtState.PhaseDuration = std::max(0.75f, baseWindupDur * 0.68f);
                fr.JustDodgeFlashFired = false;
                fr.WasActiveImpactFired = false;
                fr.SweepSign = -fr.SweepSign;
                fr.LockedTargetPos = { player.Transform.Position.X, fr.GroundY, player.Transform.Position.Z };
                ++enemy.EnemyAI.AttackSwingId;
                fr.FlashPulseTimer = fm.FlashPulseDurationSec * 1.15f;
                audioManager.PlayCue3D("EnemyWarning", fr.HandWorldPos, 0.95f, 1.24f);
                if (m_arcBoltPass)
                {
                    m_arcBoltPass->SpawnBolt(corePos, fr.HandWorldPos, fm.ImpactGoldHot, 0.65f, 0.24f);
                }
            }
            else
            {
                rtState.Phase = EnemyAttackPhase::Recovery;
                rtState.PhaseTimer = 0.0f;
                rtState.PhaseDuration = fr.IsChainSecondHit ? (baseRecovDur * 1.32f) : baseRecovDur;
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Recovery && rtState.PhaseTimer >= recovDur)
        {
            enemy.EnemyAI.IsAttacking = false;
            enemy.EnemyAI.HasSuperArmor = false;
            enemy.Combat.WeakPointActive = false;
            fr.ChainFollowupUsed = false;
            fr.IsChainSecondHit = false;
            rtState.Phase = EnemyAttackPhase::None;
            enemy.EnemyAI.CooldownTimer = std::max(cfg.MinAttackCooldownSec, rtState.CurrentAction.Cooldown);
            return false;
        }

        const Engine::f32 pt = rtState.PhaseTimer;
        if (rtState.Phase == EnemyAttackPhase::Windup)
        {
            const Engine::f32 trackStopAt = std::max(0.0f, windupDur - std::max(0.0f, rtState.CurrentAction.WindupTrackingLockSec));
            if (pt < trackStopAt && !player.Combat.IsDead)
            {
                fr.LockedTargetPos = { player.Transform.Position.X, fr.GroundY, player.Transform.Position.Z };
            }
            refreshAxes(fr.LockedTargetPos);
        }

        const Engine::f32 c2tX = fr.LockedTargetPos.X - corePos.X;
        const Engine::f32 c2tZ = fr.LockedTargetPos.Z - corePos.Z;
        const Engine::f32 distToCore = std::sqrt(c2tX * c2tX + c2tZ * c2tZ);
        const Engine::f32 visibleLead = std::min(fm.WindupCoreLead, distToCore * 0.55f);
        const System::Math::Vector3 windupFrontAnchor{
            fr.LockedTargetPos.X - fr.AttackForwardDir.X * visibleLead,
            fr.GroundY,
            fr.LockedTargetPos.Z - fr.AttackForwardDir.Z * visibleLead
        };
        const Engine::f32 visiblePeakH = std::min(fDesc.WindupPeakHeight, fm.WindupMaxVisibleHeight);
        const Engine::f32 visibleStartH = std::min(fDesc.WindupStartHeight, visiblePeakH);
        const Engine::f32 visibleLateral = std::min(fDesc.SweepSpan, fm.WindupMaxLateral);

        if (rtState.Phase == EnemyAttackPhase::Windup)
        {
            enemy.Combat.WeakPointActive = false;
            const Engine::f32 wt = std::clamp(pt / windupDur, 0.0f, 1.0f);
            const Engine::f32 easePow = std::max(0.5f, fDesc.WindupEasePower);
            const Engine::f32 easedW = std::pow(wt, easePow);
            if (!fr.JustDodgeFlashFired && (windupDur - pt) <= fDesc.JustDodgeFlashLeadSec)
            {
                triggerJustDodgeFlash();
            }

            // Crisp anticipation hold: lift weapon to apex by 78% of windup, then coil & vibrate before unleashing
            const Engine::f32 holdT = (wt < 0.78f) ? (easedW / std::pow(0.78f, easePow)) : 1.0f;
            const Engine::f32 coilBoost = (wt >= 0.78f) ? (0.35f * std::sin(((wt - 0.78f) / 0.22f) * kPi)) : 0.0f;
            const Engine::f32 shake = (wt > 0.72f && wt < 0.96f) ? (std::sin(fr.VisualTimer * 60.0f) * 0.20f) : 0.0f;
            const Engine::f32 curH = visibleStartH + (visiblePeakH - visibleStartH) * std::clamp(holdT, 0.0f, 1.0f) + coilBoost;

            switch (fDesc.Trajectory)
            {
            case Engine::Animation::FormationTrajectory::HorizontalSweep:
            {
                const Engine::f32 lat = fr.SweepSign * (visibleLateral * (0.78f + 0.22f * holdT));
                fr.HandWorldPos = {
                    windupFrontAnchor.X - fr.AttackRightDir.X * lat,
                    fr.GroundY + curH,
                    windupFrontAnchor.Z - fr.AttackRightDir.Z * lat
                };
                break;
            }
            case Engine::Animation::FormationTrajectory::TwinClap:
            {
                const Engine::f32 sep = visibleLateral * (0.85f + 0.15f * holdT);
                fr.HandWorldPos = { windupFrontAnchor.X - fr.AttackRightDir.X * sep, fr.GroundY + curH, windupFrontAnchor.Z - fr.AttackRightDir.Z * sep };
                fr.HandSecondaryPos = { windupFrontAnchor.X + fr.AttackRightDir.X * sep, fr.GroundY + curH, windupFrontAnchor.Z + fr.AttackRightDir.Z * sep };
                break;
            }
            case Engine::Animation::FormationTrajectory::LinearRush:
            {
                const Engine::f32 fwdOff = fDesc.SweepSpan * (1.0f - 0.45f * holdT);
                fr.HandWorldPos = {
                    corePos.X + fr.AttackForwardDir.X * fwdOff + fr.AttackRightDir.X * shake,
                    fr.GroundY + curH,
                    corePos.Z + fr.AttackForwardDir.Z * fwdOff + fr.AttackRightDir.Z * shake
                };
                break;
            }
            case Engine::Animation::FormationTrajectory::VerticalSlash:
            {
                const Engine::f32 backOff = std::max(fDesc.RushOvershoot, visibleLead);
                fr.HandWorldPos = {
                    fr.LockedTargetPos.X - fr.AttackForwardDir.X * backOff + shake,
                    fr.GroundY + curH,
                    fr.LockedTargetPos.Z - fr.AttackForwardDir.Z * backOff
                };
                break;
            }
            default:
                fr.HandWorldPos = { windupFrontAnchor.X + shake, fr.GroundY + curH, windupFrontAnchor.Z };
                break;
            }
            fr.ActiveHitCenters.push_back(fr.LockedTargetPos);

            fr.RecoveryFxAccum = 0.0f;
            fr.WindupArcAccum += dt;
            const Engine::f32 arcInterval = (wt > 0.65f) ? 0.12f : 0.22f;
            if (fr.WindupArcAccum >= arcInterval)
            {
                fr.WindupArcAccum = 0.0f;
                if (m_arcBoltPass)
                {
                    m_arcBoltPass->SpawnBolt(corePos, fr.HandWorldPos, fm.ImpactRedHot, 0.38f + 0.22f * wt, 0.18f);
                    if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::TwinClap)
                    {
                        m_arcBoltPass->SpawnBolt(corePos, fr.HandSecondaryPos, fm.ImpactRedHot, 0.38f + 0.22f * wt, 0.18f);
                    }
                }
            }
            if (fr.FlashPulseTimer > 0.15f && m_arcBoltPass)
            {
                m_arcBoltPass->SpawnBolt(corePos, fr.HandWorldPos, fm.ImpactGoldHot, 0.78f, 0.22f);
                if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::TwinClap)
                {
                    m_arcBoltPass->SpawnBolt(corePos, fr.HandSecondaryPos, fm.ImpactGoldHot, 0.78f, 0.22f);
                }
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Active)
        {
            enemy.Combat.WeakPointActive = false;
            const Engine::f32 at = std::clamp(pt / activeDur, 0.0f, 1.0f);
            const Engine::f32 easedA = 1.0f - std::pow(1.0f - at, std::max(0.5f, fDesc.ActiveEasePower));

            switch (fDesc.Trajectory)
            {
            case Engine::Animation::FormationTrajectory::HorizontalSweep:
            {
                const System::Math::Vector3 startPt{
                    windupFrontAnchor.X - fr.AttackRightDir.X * (fr.SweepSign * visibleLateral),
                    fr.GroundY + visiblePeakH,
                    windupFrontAnchor.Z - fr.AttackRightDir.Z * (fr.SweepSign * visibleLateral)
                };
                const System::Math::Vector3 midPt{ fr.LockedTargetPos.X, fr.GroundY + fDesc.ActiveEndHeight, fr.LockedTargetPos.Z };
                const System::Math::Vector3 endPt{
                    fr.LockedTargetPos.X + fr.AttackRightDir.X * (fr.SweepSign * fDesc.SweepSpan),
                    fr.GroundY + fDesc.ActiveEndHeight,
                    fr.LockedTargetPos.Z + fr.AttackRightDir.Z * (fr.SweepSign * fDesc.SweepSpan)
                };
                const Engine::f32 inv = 1.0f - easedA;
                fr.HandWorldPos = {
                    startPt.X * (inv * inv) + midPt.X * (2.0f * inv * easedA) + endPt.X * (easedA * easedA),
                    startPt.Y * (inv * inv) + midPt.Y * (2.0f * inv * easedA) + endPt.Y * (easedA * easedA),
                    startPt.Z * (inv * inv) + midPt.Z * (2.0f * inv * easedA) + endPt.Z * (easedA * easedA)
                };
                fr.ActiveHitCenters.push_back(fr.HandWorldPos);
                break;
            }
            case Engine::Animation::FormationTrajectory::TwinClap:
            {
                const Engine::f32 closeT = std::min(1.0f, easedA * 1.25f);
                const System::Math::Vector3 centerPt = LerpVec3(windupFrontAnchor, fr.LockedTargetPos, closeT);
                const Engine::f32 sep = visibleLateral * (1.0f - closeT);
                const Engine::f32 curH = visiblePeakH * (1.0f - closeT) + fDesc.ActiveEndHeight * closeT;
                fr.HandWorldPos = { centerPt.X - fr.AttackRightDir.X * sep, fr.GroundY + curH, centerPt.Z - fr.AttackRightDir.Z * sep };
                fr.HandSecondaryPos = { centerPt.X + fr.AttackRightDir.X * sep, fr.GroundY + curH, centerPt.Z + fr.AttackRightDir.Z * sep };
                fr.ActiveHitCenters.push_back(fr.HandWorldPos);
                fr.ActiveHitCenters.push_back(fr.HandSecondaryPos);
                if (sep < 0.8f) fr.ActiveHitCenters.push_back(fr.LockedTargetPos);
                break;
            }
            case Engine::Animation::FormationTrajectory::LinearRush:
            {
                const System::Math::Vector3 startPt{
                    corePos.X + fr.AttackForwardDir.X * (fDesc.SweepSpan * 0.55f),
                    fr.GroundY + visiblePeakH,
                    corePos.Z + fr.AttackForwardDir.Z * (fDesc.SweepSpan * 0.55f)
                };
                const System::Math::Vector3 endPt{
                    fr.LockedTargetPos.X + fr.AttackForwardDir.X * fDesc.RushOvershoot,
                    fr.GroundY + fDesc.ActiveEndHeight,
                    fr.LockedTargetPos.Z + fr.AttackForwardDir.Z * fDesc.RushOvershoot
                };
                fr.HandWorldPos = LerpVec3(startPt, endPt, easedA);
                fr.ActiveHitCenters.push_back(fr.HandWorldPos);
                break;
            }
            case Engine::Animation::FormationTrajectory::VerticalSlash:
            {
                const Engine::f32 startBack = std::max(fDesc.RushOvershoot, visibleLead);
                const Engine::f32 curH = visiblePeakH * (1.0f - easedA) + fDesc.ActiveEndHeight * easedA;
                const Engine::f32 fwdShift = -startBack + (startBack + fDesc.SweepSpan * 0.55f) * easedA;
                fr.HandWorldPos = {
                    fr.LockedTargetPos.X + fr.AttackForwardDir.X * fwdShift,
                    fr.GroundY + curH,
                    fr.LockedTargetPos.Z + fr.AttackForwardDir.Z * fwdShift
                };
                fr.ActiveHitCenters.push_back({
                    fr.LockedTargetPos.X + fr.AttackForwardDir.X * (fDesc.RushOvershoot * 0.8f),
                    fr.GroundY,
                    fr.LockedTargetPos.Z + fr.AttackForwardDir.Z * (fDesc.RushOvershoot * 0.8f)
                });
                fr.ActiveHitCenters.push_back({
                    fr.LockedTargetPos.X - fr.AttackForwardDir.X * fDesc.RushOvershoot,
                    fr.GroundY,
                    fr.LockedTargetPos.Z - fr.AttackForwardDir.Z * fDesc.RushOvershoot
                });
                break;
            }
            case Engine::Animation::FormationTrajectory::MultiStrike:
            {
                const Engine::i32 count = std::max<Engine::i32>(1, static_cast<Engine::i32>(fDesc.MultiHitCount));
                const Engine::i32 step = std::min(count - 1, static_cast<Engine::i32>(at * static_cast<Engine::f32>(count)));
                const Engine::f32 localT = (at * static_cast<Engine::f32>(count)) - static_cast<Engine::f32>(step);
                if (step != fr.LastMultiStep)
                {
                    fr.LastMultiStep = step;
                    fr.LockedTargetPos = { player.Transform.Position.X, fr.GroundY, player.Transform.Position.Z };
                    refreshAxes(fr.LockedTargetPos);
                    triggerJustDodgeFlash();
                }
                const System::Math::Vector3 liftPos{
                    fr.LockedTargetPos.X - fr.AttackForwardDir.X * (visibleLead * 0.65f),
                    fr.GroundY + std::min(visiblePeakH, 4.2f),
                    fr.LockedTargetPos.Z - fr.AttackForwardDir.Z * (visibleLead * 0.65f)
                };
                const System::Math::Vector3 slamPos{ fr.LockedTargetPos.X, fr.GroundY + fDesc.ActiveEndHeight, fr.LockedTargetPos.Z };
                fr.HandWorldPos = (localT < 0.45f)
                    ? LerpVec3(liftPos, slamPos, localT / 0.45f)
                    : LerpVec3(slamPos, liftPos, std::sin(((localT - 0.45f) / 0.55f) * kPi) * 0.65f);
                fr.ActiveHitCenters.push_back(fr.LockedTargetPos);
                break;
            }
            case Engine::Animation::FormationTrajectory::MultiPillar:
            {
                fr.HandWorldPos = { fr.LockedTargetPos.X, fr.GroundY + fDesc.ActiveEndHeight, fr.LockedTargetPos.Z };
                fr.ActiveHitCenters.push_back(fr.LockedTargetPos);
                const Engine::i32 sats = std::max<Engine::i32>(0, static_cast<Engine::i32>(fDesc.PillarCount) - 1);
                for (Engine::i32 k = 0; k < sats; ++k)
                {
                    const Engine::f32 ang = static_cast<Engine::f32>(k) * (kTwoPi / static_cast<Engine::f32>(std::max<Engine::i32>(1, sats))) + 0.4f;
                    fr.ActiveHitCenters.push_back({
                        fr.LockedTargetPos.X + std::cos(ang) * fDesc.PillarOrbitRadius,
                        fr.GroundY,
                        fr.LockedTargetPos.Z + std::sin(ang) * fDesc.PillarOrbitRadius
                    });
                }
                break;
            }
            case Engine::Animation::FormationTrajectory::MeteorDrop:
            case Engine::Animation::FormationTrajectory::OverheadSlam:
            default:
            {
                const System::Math::Vector3 startPt{ windupFrontAnchor.X, fr.GroundY + visiblePeakH, windupFrontAnchor.Z };
                const System::Math::Vector3 endPt{ fr.LockedTargetPos.X, fr.GroundY + fDesc.ActiveEndHeight, fr.LockedTargetPos.Z };
                fr.HandWorldPos = LerpVec3(startPt, endPt, easedA);
                fr.ActiveHitCenters.push_back(fr.LockedTargetPos);
                break;
            }
            }

            // Impact VFX & Audio (synchronized with actual weapon contact moment instead of frame 0)
            const System::Math::Vector3 impactPos{ fr.LockedTargetPos.X, fr.GroundY, fr.LockedTargetPos.Z };
            Engine::f32 impactThresholdAt = 0.42f;
            if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::TwinClap)
            {
                impactThresholdAt = 0.48f;
            }
            else if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::HorizontalSweep ||
                     fDesc.Trajectory == Engine::Animation::FormationTrajectory::LinearRush)
            {
                impactThresholdAt = 0.25f;
            }
            else if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::MultiPillar)
            {
                impactThresholdAt = 0.12f;
            }

            const bool isMultiStrike = (fDesc.Trajectory == Engine::Animation::FormationTrajectory::MultiStrike);
            const Engine::i32 multiCount = std::max<Engine::i32>(1, static_cast<Engine::i32>(fDesc.MultiHitCount));
            const Engine::f32 multiLocalT = isMultiStrike
                ? ((at * static_cast<Engine::f32>(multiCount)) - static_cast<Engine::f32>(std::max(0, fr.LastMultiStep)))
                : 0.0f;
            const bool readyForFirstImpact = isMultiStrike
                ? (multiLocalT >= 0.42f)
                : (at >= impactThresholdAt || pt >= fDesc.HitWindowStart + 0.14f);

            if (!fr.WasActiveImpactFired && readyForFirstImpact)
            {
                fr.WasActiveImpactFired = true;
                fr.LastImpactStep = fr.LastMultiStep;
                fr.WeaponSparkAccum = 0.0f;

                const Engine::f32 craterR = std::max(3.5f, fDesc.ImpactCraterRadius);
                if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::MeteorDrop)
                {
                    EmitGroundSlamImpactVfx(ParticlePass, camera, corePos, impactPos, craterR, fDesc.ImpactLightningRays, fm.ShakeMeteorImpact);
                    if (fDesc.SkyLightningOnImpact && m_arcBoltPass)
                    {
                        m_arcBoltPass->SpawnBolt({ impactPos.X, impactPos.Y + 18.0f, impactPos.Z }, impactPos, fm.ImpactGoldHot, 1.15f, 0.65f);
                    }
                    audioManager.PlayCue(cfg.AudioCues.BossHeavyImpact);
                }
                else if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::MultiPillar)
                {
                    EmitGroundSlamImpactVfx(ParticlePass, camera, corePos, impactPos, craterR, fDesc.ImpactLightningRays, fm.ShakeMultiPillarImpact);
                    for (std::size_t k = 1; k < fr.ActiveHitCenters.size(); ++k)
                    {
                        const auto& sat = fr.ActiveHitCenters[k];
                        if (m_fissurePass) m_fissurePass->SpawnFissure(sat, 5.2f, 2.3f, fm.ImpactRedCore, fm.ImpactRedHot, 2.6f);
                        if (m_arcBoltPass) m_arcBoltPass->SpawnBolt({ sat.X, sat.Y + 14.0f, sat.Z }, sat, fm.ImpactRedHot, 0.72f, 0.48f);
                    }
                    audioManager.PlayCue(cfg.AudioCues.HitHeavy);
                }
                else if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::VerticalSlash)
                {
                    EmitGroundSlamImpactVfx(ParticlePass, camera, corePos, impactPos, craterR, fDesc.ImpactLightningRays, fm.ShakeVerticalSlashImpact);
                    if (m_fissurePass && fDesc.ImpactFissureLineCount >= 3u)
                    {
                        m_fissurePass->SpawnFissure(
                            { impactPos.X + fr.AttackForwardDir.X * 4.2f, impactPos.Y, impactPos.Z + fr.AttackForwardDir.Z * 4.2f },
                            4.8f, 2.2f, fm.ImpactRedCore, fm.ImpactRedHot, 2.6f);
                        m_fissurePass->SpawnFissure(
                            { impactPos.X - fr.AttackForwardDir.X * 3.6f, impactPos.Y, impactPos.Z - fr.AttackForwardDir.Z * 3.6f },
                            4.4f, 2.0f, fm.ImpactRedCore, fm.ImpactRedHot, 2.5f);
                    }
                    audioManager.PlayCue(cfg.AudioCues.HitHeavy);
                }
                else
                {
                    EmitGroundSlamImpactVfx(ParticlePass, camera, corePos, impactPos, craterR, fDesc.ImpactLightningRays, fm.ShakeDefaultSlamImpact);
                    audioManager.PlayCue(cfg.AudioCues.HitHeavy);
                }
            }
            else if (isMultiStrike && fr.WasActiveImpactFired && fr.LastMultiStep != fr.LastImpactStep && multiLocalT >= 0.42f)
            {
                fr.LastImpactStep = fr.LastMultiStep;
                const bool isFin = (fr.LastMultiStep >= multiCount - 1);
                const Engine::Serialization::ShakePreset stepShake = isFin
                    ? fm.ShakeVerticalSlashImpact
                    : Engine::Serialization::ShakePreset{ fm.ShakeDefaultSlamImpact.Amplitude * 0.7f, fm.ShakeDefaultSlamImpact.Duration * 0.65f };
                EmitGroundSlamImpactVfx(ParticlePass, camera, corePos, impactPos, isFin ? 7.6f : 5.4f, isFin ? 6u : 4u, stepShake);
                audioManager.PlayCue(cfg.AudioCues.HitHeavy);
            }

            // Periodic trail bolts for sweeping / rushing / slashing attacks
            if (fDesc.Trajectory == Engine::Animation::FormationTrajectory::HorizontalSweep ||
                fDesc.Trajectory == Engine::Animation::FormationTrajectory::LinearRush ||
                fDesc.Trajectory == Engine::Animation::FormationTrajectory::VerticalSlash)
            {
                fr.WeaponSparkAccum += dt;
                if (fr.WeaponSparkAccum >= 0.065f)
                {
                    fr.WeaponSparkAccum = 0.0f;
                    if (m_arcBoltPass)
                    {
                        m_arcBoltPass->SpawnBolt(corePos, fr.HandWorldPos, fm.ImpactRedHot, 0.40f, 0.16f);
                    }
                }
            }

            // Build synthetic sphere hitboxes for active centers inside hit window
            if (pt >= fDesc.HitWindowStart && pt <= std::max(fDesc.HitWindowEnd, activeDur))
            {
                std::vector<Engine::Animation::ActiveHitBoxVolume> synthBoxes;
                synthBoxes.reserve(fr.ActiveHitCenters.size());
                const Engine::f32 dmgMult = (enemy.Combat.BaseAttackPower > 1.0f)
                    ? (fDesc.Damage / enemy.Combat.BaseAttackPower)
                    : 1.0f;
                const Engine::i32 stepBias = (fDesc.Trajectory == Engine::Animation::FormationTrajectory::MultiStrike)
                    ? (std::max<Engine::i32>(0, fr.LastMultiStep) * 4)
                    : 0;
                for (std::size_t ci = 0; ci < fr.ActiveHitCenters.size(); ++ci)
                {
                    Engine::Animation::ActiveHitBoxVolume hb{};
                    hb.IsActive = true;
                    hb.Shape = Engine::Animation::HitBoxShape::Sphere;
                    hb.WorldCenter = { fr.ActiveHitCenters[ci].X, fr.GroundY + 0.9f, fr.ActiveHitCenters[ci].Z };
                    hb.Radius = fDesc.HitRadius;
                    hb.DamageMultiplier = dmgMult;
                    hb.KnockbackForce = fDesc.KnockbackForce;
                    hb.HitStopSeconds = fDesc.HitStopSec;
                    hb.IsUnblockable = true;
                    hb.SourceEventIndex = stepBias + static_cast<Engine::i32>(ci);
                    synthBoxes.push_back(hb);
                    if (showDebugHitBoxes)
                    {
                        DebugPass.DrawSphere(hb.WorldCenter, hb.Radius, { 1.0f, 0.12f, 0.25f, 0.9f }, 16, false);
                    }
                }
                if (combatSystem.ProcessAttackerHitBoxes(
                        enemy, enemy.EnemyAI.AttackSwingId, synthBoxes, world,
                        camera, ParticlePass, audioManager, nullptr, 1.0f, battleRecord))
                {
                    playerWasStruck = true;
                }
            }
        }
        else if (rtState.Phase == EnemyAttackPhase::Recovery)
        {
            const System::Math::Vector3 restPos{
                fr.LockedTargetPos.X + fr.AttackForwardDir.X * fDesc.RecoveryRestForward + fr.AttackRightDir.X * (fr.SweepSign * fDesc.RecoveryRestRight),
                fr.GroundY + fDesc.ActiveEndHeight + std::sin(fr.VisualTimer * 5.0f) * 0.08f,
                fr.LockedTargetPos.Z + fr.AttackForwardDir.Z * fDesc.RecoveryRestForward + fr.AttackRightDir.Z * (fr.SweepSign * fDesc.RecoveryRestRight)
            };
            fr.HandWorldPos = restPos;
            fr.HandSecondaryPos = restPos;

            enemy.Combat.WeakPointActive = enemy.Combat.ExposeWeakPointOnRecovery &&
                                           !enemy.Combat.IsShieldBroken &&
                                           (enemy.Combat.CurrentShieldHP > 0.0f);
            enemy.Combat.WeakPointPosition = fr.HandWorldPos;

            if (showDebugHitBoxes && enemy.Combat.WeakPointActive)
            {
                DebugPass.DrawSphere(enemy.Combat.WeakPointPosition, enemy.Combat.WeakPointRadius, { 0.12f, 1.0f, 0.85f, 0.85f }, 16, false);
            }

            fr.WindupArcAccum = 0.0f;
            fr.RecoveryFxAccum += dt;
            const Engine::f32 recRemain = std::max(0.0f, recovDur - pt);
            if (fr.RecoveryFxAccum >= 0.22f)
            {
                fr.RecoveryFxAccum = 0.0f;
                if (m_arcBoltPass && recRemain > 0.25f)
                {
                    // Cooling cyan arcs & sparks on the grounded particle weapon clearly signal exposed weakpoint Recovery
                    m_arcBoltPass->SpawnBolt(corePos, fr.HandWorldPos, fm.ShieldBreakCyanB, 0.36f, 0.22f);
                    ParticlePass.SpawnEffect("Assets/VFX/vfx_env_electric_spark.json", fr.HandWorldPos, { 0.0f, 1.0f, 0.0f }, 0.85f);
                }
            }
        }

        return playerWasStruck;
    }

    bool FormationBossController::Update(const FormationBossUpdateParams& params)
    {
        auto& enemy                      = params.Enemy;
        auto& rtState                    = params.RuntimeState;
        auto& player                     = params.Player;
        const Engine::f32 deltaTimeSec   = params.DeltaTimeSec;
        const Engine::f32 battleElapsedSec = params.BattleElapsedSec;
        auto& world                      = params.World;
        auto& camera                     = params.Camera;
        auto& audioManager               = params.Audio;
        const auto& actionLibrary        = params.Actions;
        auto& combatSystem               = params.Combat;
        auto* battleRecord               = params.BattleRecord;
        auto& activeAttackerTokens       = params.ActiveAttackerTokens;
        const Engine::u32 maxSimultaneousAttackers = params.MaxSimultaneousAttackers;
        const bool showDebugHitBoxes     = params.ShowDebugHitBoxes;

        if (!params.VfxPasses.Particle || !params.VfxPasses.Debug)
        {
            return false;
        }
        auto& ParticlePass               = *params.VfxPasses.Particle;
        auto& DebugPass                  = *params.VfxPasses.Debug;

        const auto& cfg = GetConfig();
        const auto& fm = cfg.Formation;
        auto& fr = rtState.Formation;

        if (!enemy.Combat.HasRecordedSpawnPos)
        {
            enemy.Combat.SpawnPosition = enemy.Transform.Position;
            enemy.Combat.HasRecordedSpawnPos = true;
        }

        const Engine::f32 dt = std::min(deltaTimeSec, 0.05f);
        fr.VisualTimer += dt;
        fr.FlashPulseTimer = std::max(0.0f, fr.FlashPulseTimer - dt);

        if (fr.VisualTimer <= dt * 1.5f)
        {
            fr.GroundY = enemy.Combat.SpawnPosition.Y;
            if (enemy.EnemyAI.HoverStationary && !enemy.Combat.IsShieldBroken)
            {
                enemy.Transform.Position = {
                    enemy.Combat.SpawnPosition.X,
                    fr.GroundY + enemy.EnemyAI.HoverHeight,
                    enemy.Combat.SpawnPosition.Z
                };
                enemy.Transform.Dirty = true;
            }
            fr.HandWorldPos = enemy.Transform.Position;
            fr.HandSecondaryPos = enemy.Transform.Position;
        }

        UpdateEnrageAndBodyPhysics(enemy, rtState, dt, camera, ParticlePass, audioManager, combatSystem);

        const Engine::f32 dx = player.Transform.Position.X - enemy.Transform.Position.X;
        const Engine::f32 dz = player.Transform.Position.Z - enemy.Transform.Position.Z;
        const Engine::f32 dist = std::sqrt(dx * dx + dz * dz);

        if (enemy.EnemyAI.CooldownTimer > 0.0f)
        {
            const Engine::f32 cdRate = enemy.Combat.IsEnraged ? cfg.EnragedCooldownRate : 1.0f;
            enemy.EnemyAI.CooldownTimer = std::max(0.0f, enemy.EnemyAI.CooldownTimer - dt * cdRate);
        }

        if (!enemy.Combat.IsShieldBroken && !enemy.EnemyAI.IsAttacking && !player.Combat.IsDead)
        {
            const bool forceAttack = enemy.EnemyAI.ForceAttackNow;
            if (forceAttack ||
                (enemy.EnemyAI.CanAttack && dist <= std::max(enemy.EnemyAI.AttackRange, fm.MinAttackRange) &&
                 enemy.EnemyAI.CooldownTimer <= 0.0f && activeAttackerTokens < maxSimultaneousAttackers))
            {
                enemy.EnemyAI.ForceAttackNow = false;
                Engine::Animation::ActionAsset chosen{};
                if (EnemyAISystem::PickActionForDistance(
                        enemy, nullptr, actionLibrary, cfg, nullptr, dist, rtState.LastActionId,
                        enemy.EnemyAI.AttackSwingId + static_cast<Engine::u32>(battleElapsedSec * 100.0f),
                        chosen))
                {
                    rtState.CurrentAction = std::move(chosen);
                    rtState.HasCustomAction = true;
                    rtState.ActiveActionId = rtState.CurrentAction.Id;
                    rtState.LastActionId = rtState.CurrentAction.Id;
                    rtState.Phase = EnemyAttackPhase::Windup;
                    rtState.PhaseTimer = 0.0f;
                    rtState.PhaseDuration = std::max(0.25f, rtState.CurrentAction.WindupDuration);
                    fr.JustDodgeFlashFired = false;
                    fr.WasActiveImpactFired = false;
                    fr.ChainFollowupUsed = false;
                    fr.IsChainSecondHit = false;
                    fr.LastMultiStep = -1;
                    fr.LastImpactStep = -1;
                    fr.SweepSign = (HashFloat(static_cast<Engine::i32>(fr.VisualTimer * 100.0f)) < 0.5f) ? 1.0f : -1.0f;
                    fr.GroundY = enemy.Combat.SpawnPosition.Y;
                    fr.LockedTargetPos = { player.Transform.Position.X, fr.GroundY, player.Transform.Position.Z };

                    enemy.EnemyAI.IsAttacking = true;
                    enemy.EnemyAI.HasSuperArmor = true;
                    ++activeAttackerTokens;
                    ++enemy.EnemyAI.AttackSwingId;
                }
            }
        }

        bool playerWasStruck = false;
        const bool attacking = !enemy.Combat.IsShieldBroken && enemy.EnemyAI.IsAttacking && rtState.HasCustomAction;
        fr.ActiveHitCenters.clear();

        if (attacking)
        {
            playerWasStruck = UpdateFormationAttack(
                enemy, rtState, player, dt, world, camera,
                ParticlePass, DebugPass, audioManager,
                combatSystem, battleRecord, showDebugHitBoxes);
        }
        else
        {
            enemy.Combat.WeakPointActive = false;
            fr.WindupArcAccum = 0.0f;
            fr.RecoveryFxAccum = 0.0f;
            fr.WasActiveImpactFired = false;
            fr.LastMultiStep = -1;
            fr.LastImpactStep = -1;
        }

        // Mirror attack phase to EnemyAIComponent for HUD & TestLab
        const bool isActivelyAttackingNow = !enemy.Combat.IsShieldBroken && enemy.EnemyAI.IsAttacking && rtState.HasCustomAction;
        if (!isActivelyAttackingNow)
        {
            enemy.EnemyAI.CurrentAttackPhase = 0;
            enemy.EnemyAI.CurrentPhaseRatio = 0.0f;
            enemy.EnemyAI.CurrentAttackUnblockable = false;
        }
        else
        {
            enemy.EnemyAI.CurrentAttackPhase = static_cast<Engine::u8>(rtState.Phase);
            enemy.EnemyAI.CurrentPhaseRatio = (rtState.PhaseDuration > 0.01f)
                ? std::clamp(rtState.PhaseTimer / rtState.PhaseDuration, 0.0f, 1.0f)
                : 1.0f;
            enemy.EnemyAI.CurrentAttackUnblockable = (rtState.Phase != EnemyAttackPhase::Recovery);
        }

        SubmitFormationVisuals(enemy, rtState, dt, isActivelyAttackingNow);
        return playerWasStruck;
    }
} // namespace Game