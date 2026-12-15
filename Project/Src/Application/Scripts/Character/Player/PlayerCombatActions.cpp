#include "Application/Scripts/Character/Player/PlayerFrameContext.h"
#include "Engine/Physics/CollisionSystem.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace Game
{
    void PlayerBase::StartDataAction(
        FrameContext& ctx,
        const Engine::Animation::ActionAsset& act,
        const std::string& label,
        bool isFlashCounter,
        bool isDashAtk)
    {
        const auto& pCfg = GetConfig();
        m_dataActionActive = true;
        m_dataDodgeActive = false;
        m_dataHitReactActive = false;
        m_isJumping = false;
        m_verticalVelocity = 0.0f;
        m_comboNextQueued = false;
        m_isFlashCounterAttack = isFlashCounter;
        m_isDashAttack = isDashAtk;
        m_isSwitchSlashAttack = false;
        m_isHeavyAttack = false;
        m_activeWeaponDamageScale = GetWeaponDamageScale();
        m_activeWeaponSpeedScale = GetWeaponAttackSpeedScale();
        m_activeWeaponReachScale = m_equippedWeapon ? m_equippedWeapon->GetReachMultiplier() : 1.0f;
        m_activeWeaponPoiseScale = m_equippedWeapon ? m_equippedWeapon->GetPoiseDamageMultiplier() : 1.0f;
        m_activeWeaponUltScale = GetWeaponUltChargeScale();
        m_activeDataAction = act;
        m_dataStateLabel = label;
        ++m_dataAttackSwingId;
        m_notifySystem.ResetState();
        ctx.TrailPass.EndCurrentTrail();
        m_trailWasEmitting = false;
        ctx.Player.Animator.CrossFadeTo(act.ClipName, 0.08f, false, 0.0f);

        auto effectiveTargetPos = [](const Engine::Scene::EntityRecord& e) noexcept -> System::Math::Vector3
        {
            return e.Combat.WeakPointActive ? e.Combat.WeakPointPosition : e.Transform.Position;
        };

        if (ctx.LockedTarget)
        {
            const auto tgtPos = effectiveTargetPos(*ctx.LockedTarget);
            const Engine::f32 dx = tgtPos.X - ctx.Player.Transform.Position.X;
            const Engine::f32 dz = tgtPos.Z - ctx.Player.Transform.Position.Z;
            if (dx * dx + dz * dz > 0.01f) CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(dx, dz), 0.0f, 0.0f);
        }
        else if (ctx.HasMoveInput)
        {
            CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(ctx.CamRelMoveDir.X, ctx.CamRelMoveDir.Z), 0.0f, 0.0f);
        }
        else
        {
            const auto softId = FindBestLockOnTarget(ctx.World, pCfg.SoftLockOnRange);
            if (const auto* softTgt = softId.IsValid() ? ctx.World.FindEntity(softId) : nullptr)
            {
                const auto tgtPos = effectiveTargetPos(*softTgt);
                const Engine::f32 dx = tgtPos.X - ctx.Player.Transform.Position.X;
                const Engine::f32 dz = tgtPos.Z - ctx.Player.Transform.Position.Z;
                if (dx * dx + dz * dz > 0.01f) CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(dx, dz), 0.0f, 0.0f);
            }
        }
    }

    void PlayerBase::StartFlashCounter(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();
        m_justDodgeCounterTimer = 0.0f;
        m_justDodgeSlowTimer = 0.0f;
        ctx.Player.Combat.KnockbackVelocity = { 0.0f, 0.0f, 0.0f };

        const Engine::Scene::EntityRecord* target = m_justDodgeAttackerId.IsValid()
            ? ctx.World.FindEntity(m_justDodgeAttackerId)
            : nullptr;
        if (!target || !target->Active || target->Combat.IsDead) target = ctx.LockedTarget;
        if (!target)
        {
            const auto nearId = FindBestLockOnTarget(ctx.World, pCfg.FlashCounterSearchRange);
            target = nearId.IsValid() ? ctx.World.FindEntity(nearId) : nullptr;
        }
        m_justDodgeAttackerId = {};

        if (target)
        {
            const System::Math::Vector3 warpTarget = target->Combat.WeakPointActive
                ? target->Combat.WeakPointPosition
                : target->Transform.Position;
            const Engine::f32 dx = warpTarget.X - ctx.Player.Transform.Position.X;
            const Engine::f32 dz = warpTarget.Z - ctx.Player.Transform.Position.Z;
            const Engine::f32 dist = std::sqrt(dx * dx + dz * dz);
            const Engine::f32 maxRange = target->Combat.WeakPointActive
                ? std::max(pCfg.FlashCounterMaxRange, pCfg.FlashCounterWeakPointMaxRange)
                : pCfg.FlashCounterMaxRange;
            if (dist > 0.05f && dist <= maxRange)
            {
                const Engine::f32 nx = dx / dist;
                const Engine::f32 nz = dz / dist;
                CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(nx, nz), 0.0f, 0.0f);
                const Engine::f32 warpDist = std::max(0.0f, dist - pCfg.FlashCounterStopDistance);
                if (warpDist > 0.15f)
                {
                    const System::Math::Vector3 prevPos = ctx.Player.Transform.Position;
                    if (ctx.GhostTrailPass)
                    {
                        ctx.GhostTrailPass->CaptureEntity(ctx.Player, pCfg.FlashCounterGhostColor, pCfg.FlashCounterGhostDurationSec);
                    }
                    CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, nx, nz, warpDist, 1.0f);
                    if (ctx.ArcBoltPass)
                    {
                        ctx.ArcBoltPass->SpawnBolt(
                            { prevPos.X, prevPos.Y + 1.05f, prevPos.Z },
                            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.05f, ctx.Player.Transform.Position.Z },
                            pCfg.FlashCounterBoltColor, pCfg.FlashCounterBoltHalfWidth * 1.45f, pCfg.FlashCounterBoltLifetimeSec * 1.25f);
                        ctx.ArcBoltPass->SpawnBolt(
                            { prevPos.X, prevPos.Y + 1.35f, prevPos.Z },
                            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.35f, ctx.Player.Transform.Position.Z },
                            { 1.00f, 0.86f, 0.28f }, pCfg.FlashCounterBoltHalfWidth * 0.95f, pCfg.FlashCounterBoltLifetimeSec);
                    }
                }
            }
        }

        m_comboStepIndex = static_cast<Engine::i32>(ctx.PlayerArch->ComboActions.size()) - 1;
        const std::string fcActId = (m_equippedWeapon && !m_equippedWeapon->GetFlashCounterAction().empty())
            ? m_equippedWeapon->GetFlashCounterAction()
            : ctx.PlayerArch->ComboActions.back();
        const auto* finAct = ctx.FindActionById(fcActId);
        if (!finAct && !ctx.PlayerArch->ComboActions.empty())
        {
            finAct = ctx.FindActionById(ctx.PlayerArch->ComboActions.back());
        }
        if (finAct)
        {
            if (ctx.BattleRecord) ctx.BattleRecord->RecordFlashCounter();
            StartDataAction(ctx, *finAct, "FLASH COUNTER!", true, false);
            ctx.Player.Combat.InvincibleTimer = pCfg.FlashCounterInvincibleSec;
            m_gameCamera.TriggerFovKick(-5.0f, 0.22f);
            ctx.Camera.AddRollKick(2.4f, 0.24f);
            m_flashCounterJuicePulse = true;
            m_tutFlashCounterUsed = true;
            ctx.Combat.PushCalloutPopup(
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 2.45f, ctx.Player.Transform.Position.Z },
                "FLASH COUNTER!", true);
            ctx.AudioManager.PlayCue("FlashCounter");
        }
    }

    bool PlayerBase::TryTriggerJustDodge(FrameContext& ctx, const System::Math::Vector3& dashDir)
    {
        if (m_justDodgeTriggeredThisDodge) return false;

        Engine::Scene::EntityId attackerId{};
        if (!ctx.EnemyAI.CheckJustDodgeWindow(ctx.World, ctx.Player.Transform.Position, attackerId))
        {
            return false;
        }

        const auto& pCfg = GetConfig();
        m_justDodgeTriggeredThisDodge = true;
        ++m_justDodgeCount;
        if (ctx.BattleRecord) ctx.BattleRecord->RecordJustDodge();
        m_justDodgeSlowTimer = pCfg.JustDodgeSlowDurationSec;
        m_justDodgeCounterTimer = pCfg.JustDodgeCounterWindowSec;
        m_hasPendingLightPulse = true;
        m_pendingLightPulse = {
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.15f, ctx.Player.Transform.Position.Z },
            { 0.18f, 0.90f, 1.00f }, 13.0f, 9.0f, 0.36f
        };
        m_justDodgeAttackerId = attackerId;
        m_ultPoints = std::clamp(m_ultPoints + pCfg.UltGainOnJustDodge, 0.0f, 1.0f);
        m_dodgeCharges = std::min(pCfg.DodgeMaxCharges, m_dodgeCharges + 1);
        if (m_dodgeCharges >= pCfg.DodgeMaxCharges) m_dodgeChargeRegenTimer = 0.0f;
        // Risk-reward micro-heal on Just Dodge (+8 HP)
        if (ctx.Player.Combat.CurrentHP < ctx.Player.Combat.MaxHP)
        {
            ctx.Player.Combat.CurrentHP = std::min(ctx.Player.Combat.MaxHP, ctx.Player.Combat.CurrentHP + 8.0f);
            ctx.AudioManager.PlayCue("Heal", 0.50f, 1.08f);
        }
        ctx.Player.Combat.InvincibleTimer = std::max(ctx.Player.Combat.InvincibleTimer, pCfg.JustDodgeInvincibleSec);
        m_dataStateLabel = "JUST DODGE!";
        ctx.AudioManager.PlayCue("JustDodge");
        ctx.Camera.AddShake(pCfg.JustDodgeShake.Amplitude, pCfg.JustDodgeShake.Duration);
        ctx.Camera.AddRollKick(-2.0f, 0.24f);
        m_gameCamera.TriggerFovKick(-4.2f, 0.20f);
        m_justDodgeJuicePulse = true;
        ctx.Combat.PushCalloutPopup(
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 2.2f, ctx.Player.Transform.Position.Z },
            "JUST DODGE!", true);
        ctx.ParticlePass.SpawnEffect(
            pCfg.VfxJustDodgeFlash,
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.0f, ctx.Player.Transform.Position.Z },
            { -dashDir.X, 0.6f, -dashDir.Z }, 1.05f);
        // Signature Just-Dodge frozen cyber-phantom decoy & twin mid-air displacement streaks (NO ground ring!)
        if (ctx.GhostTrailPass)
        {
            ctx.GhostTrailPass->CaptureEntity(ctx.Player, pCfg.DodgeGhostColorCounter, 0.62f);
        }
        if (ctx.ArcBoltPass)
        {
            const System::Math::Vector3 p0{ ctx.Player.Transform.Position.X - dashDir.X * 1.9f, ctx.Player.Transform.Position.Y + 1.05f, ctx.Player.Transform.Position.Z - dashDir.Z * 1.9f };
            const System::Math::Vector3 p1{ ctx.Player.Transform.Position.X + dashDir.X * 1.5f, ctx.Player.Transform.Position.Y + 1.05f, ctx.Player.Transform.Position.Z + dashDir.Z * 1.5f };
            ctx.ArcBoltPass->SpawnBolt(p0, p1, pCfg.FlashCounterBoltColor, 0.28f, 0.34f);
            ctx.ArcBoltPass->SpawnBolt(
                { p0.X, p0.Y + 0.42f, p0.Z },
                { p1.X, p1.Y + 0.42f, p1.Z },
                { 1.00f, 0.94f, 0.72f }, 0.16f, 0.28f);
        }
        return true;
    }

    bool PlayerBase::TryTriggerDodge(FrameContext& ctx, bool canDashCancelAttack, bool canCancelHitReactForEvade)
    {
        const auto& pCfg = GetConfig();
        const bool canChainDodge = (!m_dataDodgeActive) || (m_dataDodgeElapsed >= pCfg.DodgeChainGateSec);
        const bool hasDodgeCharge = (m_dodgeCharges > 0) && (m_dodgeChainGateTimer <= 0.0f);
        if (m_dodgeBufferTimer <= 0.0f || !hasDodgeCharge || !canDashCancelAttack || !canCancelHitReactForEvade || !canChainDodge)
        {
            return false;
        }

        m_dodgeBufferTimer = 0.0f;
        m_attackBufferTimer = 0.0f;
        m_heavyBufferTimer = 0.0f;
        m_comboNextQueued = false;
        --m_dodgeCharges;
        m_dodgeChainGateTimer = pCfg.DodgeChainGateSec;
        m_dodgeCooldown = (m_dodgeCharges <= 0) ? pCfg.DodgeCooldownSec : pCfg.DodgeChainGateSec;

        ctx.Player.Combat.HitStopTimer = 0.0f;
        ctx.Player.Animator.TimeScale = 1.0f;
        ctx.Player.Combat.KnockbackVelocity = { 0.0f, 0.0f, 0.0f };

        m_dataActionActive = false;
        m_dataHitReactActive = false;
        m_dataDodgeActive = true;
        m_dodgeIsAirborne = m_isJumping;
        if (m_dodgeIsAirborne)
        {
            m_verticalVelocity = std::max(m_verticalVelocity, 0.0f) * 0.25f;
        }
        m_dodgeDuration = std::max(0.16f, ctx.PlayerArch->DodgeDuration);
        m_dataDodgeTimer = m_dodgeDuration;
        m_dataDodgeElapsed = 0.0f;
        m_justDodgeTriggeredThisDodge = false;
        m_comboStepIndex = -1;
        m_isFlashCounterAttack = false;
        m_isDashAttack = false;
        m_isHeavyAttack = false;
        m_dataStateLabel = m_dodgeIsAirborne ? "AIR DASH" : "DASH";
        ctx.TrailPass.EndCurrentTrail();
        m_trailWasEmitting = false;

        System::Math::Vector3 dashDir = ctx.HasMoveInput ? ctx.CamRelMoveDir : ctx.Player.Transform.GetForward();
        dashDir.Y = 0.0f;
        const Engine::f32 dLen = std::sqrt(dashDir.X * dashDir.X + dashDir.Z * dashDir.Z);
        if (dLen > 1e-4f) { dashDir.X /= dLen; dashDir.Z /= dLen; }
        else { dashDir = { 0.0f, 0.0f, 1.0f }; }
        m_dodgeDirection = dashDir;
        bool useBackDashClip = false;
        if (ctx.LockedTarget && !m_dodgeIsAirborne && ctx.PlayerMesh && ctx.PlayerMesh->FindAnimationClip("Dash_B") != nullptr)
        {
            const System::Math::Vector3 lockPos = ctx.LockedTarget->Combat.WeakPointActive
                ? ctx.LockedTarget->Combat.WeakPointPosition
                : ctx.LockedTarget->Transform.Position;
            const Engine::f32 tdx = lockPos.X - ctx.Player.Transform.Position.X;
            const Engine::f32 tdz = lockPos.Z - ctx.Player.Transform.Position.Z;
            const Engine::f32 tLen = std::hypot(tdx, tdz);
            if (tLen > 0.1f)
            {
                const Engine::f32 dotToTarget = dashDir.X * (tdx / tLen) + dashDir.Z * (tdz / tLen);
                if (dotToTarget < -0.35f)
                {
                    useBackDashClip = true;
                    // Face target while back-stepping for crisp lock-on silhouette
                    CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(tdx, tdz), 0.0f, 0.0f);
                }
            }
        }
        if (!useBackDashClip)
        {
            CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(dashDir.X, dashDir.Z), 0.0f, 0.0f);
        }

        ctx.Player.Combat.InvincibleTimer = std::max(pCfg.DodgeMinInvincibleSec, m_dodgeDuration + pCfg.DodgeInvinciblePadSec);
        ctx.Player.Animator.CrossFadeTo(useBackDashClip ? std::string("Dash_B") : ctx.PlayerArch->Clips.Dodge, 0.03f, false, 0.0f);
        m_isSprinting = ctx.HasMoveInput && !m_dodgeIsAirborne;

        if (!TryTriggerJustDodge(ctx, dashDir))
        {
            ctx.AudioManager.PlayCue("Dash");
            ctx.ParticlePass.SpawnEffect(
                pCfg.VfxDodgeDust,
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.15f, ctx.Player.Transform.Position.Z },
                { -dashDir.X, 0.4f, -dashDir.Z });
        }
        return true;
    }

    bool PlayerBase::TryTriggerAttack(FrameContext& ctx, bool canCancelHitReactForEvade, bool canCancelHitReactForAction)
    {
        if (m_attackBufferTimer <= 0.0f || m_isJumping)
        {
            return false;
        }

        const auto& pCfg = GetConfig();
        if (m_justDodgeCounterTimer > 0.0f && !m_dataActionActive && canCancelHitReactForEvade)
        {
            m_attackBufferTimer = 0.0f;
            m_dataDodgeActive = false;
            m_dodgeIsAirborne = false;
            m_dataHitReactActive = false;
            StartFlashCounter(ctx);
            return true;
        }
        if (m_dataDodgeActive && m_dataDodgeElapsed >= pCfg.DashAttackMinElapsedSec)
        {
            m_attackBufferTimer = 0.0f;
            m_dataDodgeActive = false;
            m_dodgeIsAirborne = false;
            ctx.Player.Combat.KnockbackVelocity = { 0.0f, 0.0f, 0.0f };
            m_comboStepIndex = 0;
            const std::string dashActId = (m_equippedWeapon && !m_equippedWeapon->GetDashAttackAction().empty())
                ? m_equippedWeapon->GetDashAttackAction()
                : ResolveComboActionId(0, ctx.PlayerArch->ComboActions);
            const auto* firstAct = ctx.FindActionById(dashActId);
            if (!firstAct && !ctx.PlayerArch->ComboActions.empty())
            {
                firstAct = ctx.FindActionById(ctx.PlayerArch->ComboActions[0]);
            }
            if (firstAct)
            {
                StartDataAction(ctx, *firstAct, "DASH SLASH", false, true);
            }
            return true;
        }
        if (!m_dataActionActive && !m_dataDodgeActive && canCancelHitReactForAction)
        {
            m_attackBufferTimer = 0.0f;
            m_dataHitReactActive = false;
            m_comboStepIndex = 0;
            const std::string firstActId = ResolveComboActionId(0, ctx.PlayerArch->ComboActions);
            const auto* firstAct = ctx.FindActionById(firstActId);
            if (!firstAct && !ctx.PlayerArch->ComboActions.empty())
            {
                firstAct = ctx.FindActionById(ctx.PlayerArch->ComboActions[0]);
            }
            if (firstAct)
            {
                StartDataAction(ctx, *firstAct, "COMBO 1", false, false);
            }
            return true;
        }
        if (m_dataActionActive)
        {
            m_comboNextQueued = true;
            return true;
        }
        return false;
    }

    void PlayerBase::TryTriggerJump(FrameContext& ctx, Engine::f32 activeActionFrame, bool canCancelHitReactForAction)
    {
        if (m_jumpBufferTimer <= 0.0f || m_isJumping || m_dataDodgeActive || !canCancelHitReactForAction)
        {
            return;
        }
        const bool canJumpCancelAttack = (!m_dataActionActive) ||
            (activeActionFrame >= static_cast<Engine::f32>(m_activeDataAction.Timeline.Phases.CancelStartFrame + 2));
        if (!canJumpCancelAttack)
        {
            return;
        }

        const auto& pCfg = GetConfig();
        m_jumpBufferTimer = 0.0f;
        m_dataActionActive = false;
        m_dataHitReactActive = false;
        m_comboStepIndex = -1;
        m_comboNextQueued = false;
        m_isJumping = true;
        m_verticalVelocity = pCfg.JumpInitialVelocity;
        m_jumpElapsed = 0.0f;
        m_dataStateLabel = "JUMP";
        ctx.Player.Animator.CrossFadeTo(pCfg.JumpClipName, 0.06f, false, 0.0f);
        ctx.AudioManager.PlayCue("Jump");
        ctx.ParticlePass.SpawnEffect(
            pCfg.VfxDodgeDust,
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.1f, ctx.Player.Transform.Position.Z },
            { 0.0f, 1.0f, 0.0f });
    }

    void PlayerBase::UpdateActiveDodge(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();
        const Engine::f32 dodgeDt = std::min(std::max(ctx.UnscaledDeltaTimeSec, 0.0f), 0.05f);
        const Engine::f32 u = std::clamp(m_dataDodgeElapsed / std::max(0.05f, m_dodgeDuration), 0.0f, 1.0f);
        const Engine::f32 speedCurve = pCfg.DodgeSpeedCurveStart - pCfg.DodgeSpeedCurveDrop * (u * u);
        const Engine::f32 stepDist = ctx.PlayerArch->DodgeSpeed * speedCurve * dodgeDt;

        constexpr int kSubSteps = 2;
        const Engine::f32 subDist = stepDist / static_cast<Engine::f32>(kSubSteps);
        for (int s = 0; s < kSubSteps; ++s)
        {
            CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, m_dodgeDirection.X, m_dodgeDirection.Z, subDist, 1.0f);
        }

        if (!m_justDodgeTriggeredThisDodge && m_dataDodgeElapsed <= pCfg.DodgeJustWindowSec)
        {
            TryTriggerJustDodge(ctx, m_dodgeDirection);
        }

        m_dataDodgeElapsed += dodgeDt;
        m_dataDodgeTimer -= dodgeDt;
        m_ghostCaptureTimer += dodgeDt;
        if (ctx.GhostTrailPass && m_ghostCaptureTimer >= pCfg.DodgeGhostIntervalSec)
        {
            m_ghostCaptureTimer = 0.0f;
            const System::Math::Vector3 ghostCol = (m_justDodgeCounterTimer > 0.0f)
                ? pCfg.DodgeGhostColorCounter
                : pCfg.DodgeGhostColorNormal;
            ctx.GhostTrailPass->CaptureEntity(ctx.Player, ghostCol, pCfg.DodgeGhostDurationSec);
        }

        const bool lateMoveCancel = (m_dataDodgeTimer <= pCfg.DodgeLateCancelSec) && ctx.HasMoveInput && !m_dodgeIsAirborne;
        if (m_dataDodgeTimer <= 0.0f || lateMoveCancel)
        {
            m_dataDodgeActive = false;
            m_dodgeIsAirborne = false;
            if (!m_isJumping) m_dataStateLabel = ctx.HasMoveInput ? "RUN" : "IDLE";
        }
    }

    void PlayerBase::UpdateJumpPhysics(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();
        m_jumpElapsed += ctx.DeltaTimeSec;
        const Engine::f32 gravScale = (m_dataDodgeActive && m_dodgeIsAirborne) ? pCfg.AirDashGravityScale : 1.0f;
        m_verticalVelocity -= pCfg.JumpGravity * gravScale * ctx.DeltaTimeSec;
        ctx.Player.Transform.Position.Y += m_verticalVelocity * ctx.DeltaTimeSec;
        ctx.Player.Transform.Dirty = true;

        Engine::f32 groundY = 0.0f;
        if (m_jumpElapsed >= 0.12f && m_verticalVelocity <= 0.0f &&
            PhysicsCollisionSystem::SampleGroundHeight(ctx.World, ctx.MeshLibrary, ctx.Player.Transform.Position, 0.8f, 3.0f, groundY) &&
            ctx.Player.Transform.Position.Y <= groundY + 0.06f)
        {
            ctx.Player.Transform.Position.Y = groundY;
            const bool wasPlunging = m_isPlunging;
            m_isJumping = false;
            m_isPlunging = false;
            m_dodgeIsAirborne = false;
            m_verticalVelocity = 0.0f;
            if (!m_dataDodgeActive) m_dataStateLabel = "IDLE";
            ctx.AudioManager.PlayCue("Land");
            if (!wasPlunging)
            {
                ctx.ParticlePass.SpawnEffect(
                    pCfg.VfxDodgeDust,
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.08f, ctx.Player.Transform.Position.Z },
                    { 0.0f, 0.65f, 0.0f }, 0.65f);
            }

            if (wasPlunging)
            {
                m_tutPlungeLanded = true;
                const Engine::f32 plungeRadius = std::max(1.2f, pCfg.PlungeRadius);
                const Engine::f32 plungeRSq = plungeRadius * plungeRadius;
                const Engine::f32 plungeDmg = std::max(6.0f, pCfg.PlungeDamage) * GetWeaponDamageScale();
                for (auto& enemy : ctx.World.GetEntities())
                {
                    if (!enemy.Active || !enemy.Combat.IsAlive() || enemy.Combat.Team != Engine::Scene::CombatTeam::Enemy) continue;
                    const System::Math::Vector3 tgtPos = enemy.Combat.WeakPointActive ? enemy.Combat.WeakPointPosition : enemy.Transform.Position;
                    const Engine::f32 edx = tgtPos.X - ctx.Player.Transform.Position.X;
                    const Engine::f32 edy = std::abs(tgtPos.Y - ctx.Player.Transform.Position.Y);
                    const Engine::f32 edz = tgtPos.Z - ctx.Player.Transform.Position.Z;
                    if (edy <= 2.8f && (edx * edx + edz * edz) <= plungeRSq)
                    {
                        ctx.Combat.ApplyDirectDamage(
                            ctx.Player, enemy, plungeDmg, pCfg.PlungeKnockback, 0.08f, false,
                            ctx.World, ctx.Camera, ctx.ParticlePass, ctx.AudioManager, ctx.BattleRecord);
                    }
                }
                ctx.Camera.AddShake(0.24f, 0.20f);
                m_gameCamera.TriggerFovKick(-3.0f, 0.16f);
                ctx.Camera.AddRollKick(1.6f, 0.18f);
                ctx.AudioManager.PlayCue("HitHeavy");
                // Plunge Impact: Crossed 3D Spatial Reality-Tear Slashes (NO vertical rod, NO ground fissure!)
                const bool isDual = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
                const System::Math::Vector3 pCol = isDual
                    ? System::Math::Vector3{ 1.00f, 0.78f, 0.24f }
                    : System::Math::Vector3{ 0.20f, 0.92f, 1.00f };
                const System::Math::Vector3 pSec = isDual
                    ? System::Math::Vector3{ 0.96f, 0.98f, 1.00f }
                    : System::Math::Vector3{ 1.00f, 0.84f, 0.32f };
                if (ctx.GhostTrailPass)
                {
                    ctx.GhostTrailPass->CaptureEntity(ctx.Player, pCol, 0.38f);
                }
                if (ctx.SpatialRiftPass)
                {
                    const System::Math::Vector3 fwd = ctx.Player.Transform.GetForward();
                    const System::Math::Vector3 right{ fwd.Z, 0.0f, -fwd.X };
                    const System::Math::Vector3 riftCenter{
                        ctx.Player.Transform.Position.X + fwd.X * 1.15f,
                        ctx.Player.Transform.Position.Y + 0.95f,
                        ctx.Player.Transform.Position.Z + fwd.Z * 1.15f
                    };
                    const System::Math::Vector3 dirA{ right.X * 0.92f + fwd.X * 0.20f,  0.34f, right.Z * 0.92f + fwd.Z * 0.20f };
                    const System::Math::Vector3 dirB{ right.X * 0.90f - fwd.X * 0.22f, -0.34f, right.Z * 0.90f - fwd.Z * 0.22f };
                    ctx.SpatialRiftPass->SpawnRift(riftCenter, dirA, 5.2f, 0.42f, 0.34f, pCol, pSec, 2.3f, 0.08f);
                    ctx.SpatialRiftPass->SpawnRift(riftCenter, dirB, 4.4f, 0.34f, 0.28f, pSec, pCol, 2.0f, -0.07f);
                }
                m_hasPendingLightPulse = true;
                m_pendingLightPulse = {
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.2f, ctx.Player.Transform.Position.Z },
                    pCol, 14.0f, 11.0f, 0.34f
                };
                ctx.ParticlePass.SpawnEffect(
                    "Assets/VFX/Hit_PlayerUltLightning.json",
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.85f, ctx.Player.Transform.Position.Z },
                    { 0.0f, 1.0f, 0.0f }, 1.45f);
                ctx.ParticlePass.SpawnEffect(
                    "Assets/VFX/Hit_PlayerSwordHeavy.json",
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.75f, ctx.Player.Transform.Position.Z },
                    { 0.0f, 1.0f, 0.0f }, 1.25f);
                ctx.Combat.PushCalloutPopup(
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 2.15f, ctx.Player.Transform.Position.Z },
                    "PLUNGE IMPACT!", true);
            }
        }
    }

    void PlayerBase::UpdateActiveActionState(FrameContext& ctx, bool clipFinished)
    {
        const auto& pCfg = GetConfig();
        const auto& tl = m_activeDataAction.Timeline;
        const Engine::f32 curFrame = ctx.Player.Animator.GetCurrentFrame(static_cast<Engine::f32>(std::max(1, tl.FrameRate)));

        // Soft homing rotation during attack Windup so slow swings stay aligned with moving targets
        const Engine::Scene::EntityRecord* homingTarget = ctx.LockedTarget;
        if (!homingTarget && curFrame < static_cast<Engine::f32>(tl.Phases.WindupEndFrame))
        {
            const auto softId = FindBestLockOnTarget(ctx.World, pCfg.SoftLockOnRange);
            if (softId.IsValid()) homingTarget = ctx.World.FindEntity(softId);
        }
        if (homingTarget && homingTarget->Active && homingTarget->Combat.IsAlive() &&
            curFrame < static_cast<Engine::f32>(tl.Phases.WindupEndFrame))
        {
            const System::Math::Vector3 tgtPos = homingTarget->Combat.WeakPointActive
                ? homingTarget->Combat.WeakPointPosition
                : homingTarget->Transform.Position;
            const Engine::f32 hdx = tgtPos.X - ctx.Player.Transform.Position.X;
            const Engine::f32 hdz = tgtPos.Z - ctx.Player.Transform.Position.Z;
            if (hdx * hdx + hdz * hdz > 0.04f)
            {
                CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(hdx, hdz), 12.0f, ctx.DeltaTimeSec * ctx.Player.Animator.TimeScale);
            }
        }

        const Engine::f32 stepMult = m_isDashAttack
            ? pCfg.DashAttackStepMultiplier
            : (m_isFlashCounterAttack ? pCfg.FlashCounterStepMultiplier : 1.0f);
        if (tl.Phases.StepSpeed > 0.01f &&
            curFrame >= static_cast<Engine::f32>(tl.Phases.StepStartFrame) &&
            curFrame <= static_cast<Engine::f32>(tl.Phases.StepEndFrame))
        {
            const auto fwd = ctx.Player.Transform.GetForward();
            const Engine::f32 stepDt = ctx.DeltaTimeSec * ctx.Player.Animator.TimeScale * m_activeWeaponSpeedScale;
            Engine::f32 effStepSpeed = tl.Phases.StepSpeed * stepMult;
            // Clamp lunge distance when already in close melee range so swings don't overshoot behind the enemy
            if (homingTarget && homingTarget->Active && homingTarget->Combat.IsAlive())
            {
                const System::Math::Vector3 tgtPos = homingTarget->Combat.WeakPointActive
                    ? homingTarget->Combat.WeakPointPosition
                    : homingTarget->Transform.Position;
                const Engine::f32 dist = std::hypot(tgtPos.X - ctx.Player.Transform.Position.X, tgtPos.Z - ctx.Player.Transform.Position.Z);
                const Engine::f32 minStandoff = ctx.Player.Combat.HurtBoxRadius + homingTarget->Combat.HurtBoxRadius + 0.35f;
                if (dist <= minStandoff)
                {
                    effStepSpeed *= 0.12f;
                }
                else if (dist < minStandoff + 1.2f)
                {
                    effStepSpeed *= std::clamp((dist - minStandoff) / 1.2f, 0.15f, 1.0f);
                }
            }
            CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, fwd.X, fwd.Z, effStepSpeed, stepDt);
        }

        const std::size_t comboCount = ResolveComboCount(ctx.PlayerArch->ComboActions);
        if ((m_comboNextQueued || m_attackBufferTimer > 0.0f) && m_comboStepIndex >= 0 &&
            static_cast<std::size_t>(m_comboStepIndex + 1) < comboCount &&
            curFrame >= static_cast<Engine::f32>(tl.Phases.CancelStartFrame))
        {
            m_attackBufferTimer = 0.0f;
            ++m_comboStepIndex;
            const std::string nextActId = ResolveComboActionId(m_comboStepIndex, ctx.PlayerArch->ComboActions);
            const auto* nextAct = ctx.FindActionById(nextActId);
            if (!nextAct && static_cast<std::size_t>(m_comboStepIndex) < ctx.PlayerArch->ComboActions.size())
            {
                nextAct = ctx.FindActionById(ctx.PlayerArch->ComboActions[static_cast<std::size_t>(m_comboStepIndex)]);
            }
            if (nextAct)
            {
                StartDataAction(ctx, *nextAct, "COMBO " + std::to_string(m_comboStepIndex + 1), false, false);
                if (static_cast<std::size_t>(m_comboStepIndex + 1) >= comboCount)
                {
                    m_gameCamera.TriggerFovKick(-2.8f, 0.16f);
                }
            }
        }
        else if (ctx.HasMoveInput && curFrame >= static_cast<Engine::f32>(tl.Phases.CancelStartFrame + 4))
        {
            m_dataActionActive = false;
            m_isFlashCounterAttack = false;
            m_isDashAttack = false;
            m_comboStepIndex = -1;
            m_comboNextQueued = false;
            m_dataStateLabel = "RUN";
            ctx.Player.Animator.CrossFadeTo(ctx.PlayerArch->Clips.Run, 0.08f, true, 0.0f);
        }
        else if (clipFinished)
        {
            m_dataActionActive = false;
            m_isFlashCounterAttack = false;
            m_isDashAttack = false;
            m_comboStepIndex = -1;
            m_comboNextQueued = false;
            m_dataStateLabel = "IDLE";
        }
    }

    void PlayerBase::ProcessActiveActionNotifies(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();
        bool emittedTrailThisFrame = false;

        if (m_dataActionActive)
        {
            const auto& tl = m_activeDataAction.Timeline;
            const Engine::f32 curFrame = ctx.Player.Animator.GetCurrentFrame(static_cast<Engine::f32>(std::max(1, tl.FrameRate)));

            m_notifySystem.UpdateRuntimeNotifies(tl, ctx.PlayerMesh->GetSkeleton(), ctx.Player.Animator, ctx.Player.Transform.WorldMatrix, curFrame);

            for (const auto& vfx : m_notifySystem.GetTriggeredVFXThisFrame())
            {
                if (!vfx.AssetPath.empty())
                {
                    ctx.ParticlePass.SpawnEffect(vfx.AssetPath, vfx.WorldPosition, vfx.Direction);
                }
            }
            for (const auto& trail : m_notifySystem.GetActiveWeaponTrailsThisFrame())
            {
                System::Math::Vector3 baseWS = trail.SwordBaseWS;
                System::Math::Vector3 tipWS = trail.SwordTipWS;
                const System::Math::Vector3* wpnBaseOff = m_equippedWeapon ? &m_equippedWeapon->GetDefinition().TrailBaseOffset : nullptr;
                const System::Math::Vector3* wpnTipOff  = m_equippedWeapon ? &m_equippedWeapon->GetDefinition().TrailTipOffset  : nullptr;
                CharacterBase::ComputeWeaponTrailPoints(ctx.Player, ctx.PlayerArch, ctx.MeshLibrary, baseWS, tipWS, wpnBaseOff, wpnTipOff);

                const bool isDual = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
                System::Math::Vector4 trailCol = trail.Color;
                Engine::f32 widthScale = trail.WidthScale;
                if (m_isFlashCounterAttack)
                {
                    trailCol = pCfg.FlashCounterTrailColor;
                    widthScale *= 1.20f;
                }
                else if (isDual)
                {
                    // Sharp electric-amber/cyan streak for rapid DualBlades style
                    trailCol = { 1.00f, 0.78f, 0.22f, 0.94f };
                    widthScale *= 0.86f;
                }
                else if (m_isHeavyAttack || m_comboStepIndex >= 3)
                {
                    // Crimson-gold heavy finisher arc for GreatSword
                    trailCol = { 1.00f, 0.34f, 0.22f, 0.96f };
                    widthScale *= 1.18f;
                }
                // Combo Rank A (18+) / S (30+) Overdrive Weapon Trail Evolution!
                const Engine::u32 trailCombo = ctx.Combat.GetPlayerComboCount();
                Engine::f32 trailEmissive = trail.EmissiveIntensity;
                if (trailCombo >= 30u)
                {
                    widthScale *= 1.24f;
                    trailEmissive *= 1.42f;
                    trailCol.X = std::min(1.0f, trailCol.X * 0.78f + 0.25f);
                    trailCol.Y = std::min(1.0f, trailCol.Y * 0.80f + 0.20f);
                    trailCol.Z = std::min(1.0f, trailCol.Z * 0.80f + 0.16f);
                }
                else if (trailCombo >= 18u)
                {
                    widthScale *= 1.12f;
                    trailEmissive *= 1.22f;
                }
                ctx.TrailPass.AddSample(baseWS, tipWS, trailCol, trailEmissive * 1.25f, widthScale * 1.30f, 0.30f);
                emittedTrailThisFrame = true;
            }
            for (const auto& aud : m_notifySystem.GetTriggeredAudioThisFrame())
            {
                const bool isDual = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
                // Musical 4-step combo pitch arc (rising flow -> deep satisfying finisher) + gentle organic variation
                static constexpr Engine::f32 kComboArc[4] = { 0.95f, 1.00f, 1.05f, 0.89f };
                const Engine::f32 comboPitch = (m_comboStepIndex >= 0 && m_comboStepIndex < 4)
                    ? kComboArc[m_comboStepIndex]
                    : 1.00f;
                const Engine::f32 pitchJitter = 0.97f + static_cast<Engine::f32>((m_dataAttackSwingId * 37u) % 7u) * 0.01f;
                const Engine::f32 stancePitch = isDual ? 1.04f : 0.90f;
                const Engine::f32 stanceVol = isDual ? 0.78f : 0.94f;
                ctx.AudioManager.PlaySE(aud.AssetPath, aud.Volume * stanceVol, comboPitch * stancePitch * pitchJitter);
            }
            const auto& rawHitBoxes = m_notifySystem.GetActiveRuntimeHitBoxes();
            std::vector<Engine::Animation::ActiveHitBoxVolume> scaledHitBoxes;
            const std::vector<Engine::Animation::ActiveHitBoxVolume>* activeHitBoxesPtr = &rawHitBoxes;
            if (!rawHitBoxes.empty() && std::abs(m_activeWeaponReachScale - 1.0f) > 0.01f)
            {
                scaledHitBoxes = rawHitBoxes;
                for (auto& hb : scaledHitBoxes)
                {
                    hb.Radius *= m_activeWeaponReachScale;
                    hb.CapsuleHalfHeight *= m_activeWeaponReachScale;
                    hb.BoxHalfExtents.X *= m_activeWeaponReachScale;
                    hb.BoxHalfExtents.Y *= m_activeWeaponReachScale;
                    hb.BoxHalfExtents.Z *= m_activeWeaponReachScale;
                }
                activeHitBoxesPtr = &scaledHitBoxes;
            }
            if (ctx.ShowDebugHitBoxes)
            {
                const System::Math::Vector4 activeRed{ 1.0f, 0.14f, 0.14f, 0.95f };
                for (const auto& hb : *activeHitBoxesPtr)
                {
                    CharacterBase::DebugDrawHitBoxVolume(ctx.DebugPass, hb, activeRed, 20);
                }
            }

            Engine::u32 hitsLanded = 0;
            // Style Rank combat synergy bonus (Rank A 18+: +6% dmg / +15% ult, Rank S 30+: +12% dmg / +25% ult)
            const Engine::u32 curCombo = ctx.Combat.GetPlayerComboCount();
            const Engine::f32 styleDmgScale = (curCombo >= 30u) ? 1.12f : ((curCombo >= 18u) ? 1.06f : 1.0f);
            const Engine::f32 styleUltScale = (curCombo >= 30u) ? 1.25f : ((curCombo >= 18u) ? 1.15f : 1.0f);
            const bool isDualNow = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
            const Engine::f32 switchDmgBonus = (m_isSwitchSlashAttack && !isDualNow) ? 1.28f : 1.0f;
            const Engine::f32 switchPoiseBonus = (m_isSwitchSlashAttack && !isDualNow) ? 1.45f : 1.0f;

            const Engine::f32 extraMult = (m_isFlashCounterAttack
                ? pCfg.FlashCounterDamageMultiplier
                : (m_isDashAttack ? pCfg.DashAttackDamageMultiplier : 1.0f)) * m_activeWeaponDamageScale * styleDmgScale * switchDmgBonus;
            ctx.Combat.ProcessAttackerHitBoxes(
                ctx.Player, m_dataAttackSwingId, *activeHitBoxesPtr,
                ctx.World, ctx.Camera, ctx.ParticlePass, ctx.AudioManager,
                &hitsLanded, extraMult, ctx.BattleRecord, m_activeWeaponPoiseScale * switchPoiseBonus);

            if (hitsLanded > 0)
            {
                if (m_comboStepIndex >= 0) m_lastComboHitStep = m_comboStepIndex + 1;
                if (m_isHeavyAttack) m_tutHeavyHit = true;
                if (m_isDashAttack) m_tutDashAttackHit = true;
                const Engine::f32 actionUltScale = m_isFlashCounterAttack
                    ? 2.0f
                    : (m_isHeavyAttack
                        ? 1.5f
                        : pCfg.ComboUltGainScales[static_cast<std::size_t>(std::clamp(m_comboStepIndex, 0, 3))]);
                const Engine::f32 switchUltBonus = (m_isSwitchSlashAttack && isDualNow) ? 0.08f : 0.0f;
                const Engine::f32 gain = pCfg.UltGainOnHit * actionUltScale * m_activeWeaponUltScale * styleUltScale * static_cast<Engine::f32>(hitsLanded) + switchUltBonus;
                m_ultPoints = std::clamp(m_ultPoints + gain, 0.0f, 1.0f);

                // Signature Player-Only Aerial / Spatial Cyber-Blade VFX on impact (ZERO ground fissures/rings!)
                const bool isDual = isDualNow;
                const auto fwd = ctx.Player.Transform.GetForward();
                const System::Math::Vector3 right{ fwd.Z, 0.0f, -fwd.X };
                const System::Math::Vector3 impactSpot{
                    ctx.Player.Transform.Position.X + fwd.X * 1.85f,
                    ctx.Player.Transform.Position.Y,
                    ctx.Player.Transform.Position.Z + fwd.Z * 1.85f
                };
                const System::Math::Vector3 ic{ impactSpot.X, impactSpot.Y + 1.25f, impactSpot.Z };

                if (!isDual && (m_isHeavyAttack || m_isSwitchSlashAttack || m_comboStepIndex >= 3 || m_isFlashCounterAttack))
                {
                    // Heavy Stance signature: razor-sharp cyber-optical blade cut slicing across the target!
                    if (ctx.GhostTrailPass)
                    {
                        ctx.GhostTrailPass->CaptureEntity(ctx.Player, { 0.16f, 0.90f, 1.00f }, 0.28f);
                    }
                    if (ctx.SpatialRiftPass)
                    {
                        const System::Math::Vector3 primaryCol = { 0.14f, 0.92f, 1.00f };
                        const System::Math::Vector3 secondaryCol = (m_isFlashCounterAttack)
                            ? System::Math::Vector3{ 0.94f, 0.99f, 1.00f }
                            : System::Math::Vector3{ 1.00f, 0.80f, 0.26f };
                        const System::Math::Vector3 slashDirA{ right.X * 0.92f, 0.38f, right.Z * 0.92f };
                        const Engine::f32 lenA = (m_isFlashCounterAttack || m_comboStepIndex >= 3) ? 5.6f : 4.5f;
                        const Engine::f32 widA = (m_isFlashCounterAttack || m_comboStepIndex >= 3) ? 0.40f : 0.32f;
                        ctx.SpatialRiftPass->SpawnRift(ic, slashDirA, lenA, widA, 0.32f, primaryCol, secondaryCol, 2.3f, 0.08f);

                        if (m_isFlashCounterAttack || m_comboStepIndex >= 3)
                        {
                            const System::Math::Vector3 slashDirB{ right.X * 0.88f, -0.44f, right.Z * 0.88f };
                            ctx.SpatialRiftPass->SpawnRift(ic, slashDirB, 4.4f, 0.32f, 0.26f, secondaryCol, primaryCol, 2.0f, -0.07f);
                        }
                    }
                }
                else if (isDual && (m_isHeavyAttack || m_isSwitchSlashAttack || m_comboStepIndex >= 2 || m_isDashAttack || m_isFlashCounterAttack))
                {
                    // Speed Stance signature: golden phantom echo + needle-sharp tactical optical slice
                    if (ctx.GhostTrailPass)
                    {
                        ctx.GhostTrailPass->CaptureEntity(ctx.Player, { 1.00f, 0.78f, 0.22f }, 0.26f);
                    }
                    if (ctx.SpatialRiftPass)
                    {
                        const Engine::f32 tilt = (m_comboStepIndex % 2 == 0) ? 0.34f : -0.32f;
                        const System::Math::Vector3 slashDir{ right.X * 0.94f, tilt, right.Z * 0.94f };
                        const Engine::f32 len = (m_comboStepIndex >= 3 || m_isFlashCounterAttack) ? 4.8f : 3.8f;
                        const Engine::f32 wid = (m_comboStepIndex >= 3 || m_isFlashCounterAttack) ? 0.34f : 0.26f;
                        ctx.SpatialRiftPass->SpawnRift(
                            ic, slashDir, len, wid, 0.26f,
                            { 1.00f, 0.78f, 0.22f }, { 0.16f, 0.92f, 1.00f }, 2.15f, (tilt > 0.0f) ? 0.09f : -0.09f);

                        if (m_isFlashCounterAttack || m_comboStepIndex >= 3)
                        {
                            const System::Math::Vector3 crossDir{ right.X * 0.90f, -tilt * 1.15f, right.Z * 0.90f };
                            ctx.SpatialRiftPass->SpawnRift(
                                ic, crossDir, 4.0f, 0.28f, 0.22f,
                                { 0.16f, 0.92f, 1.00f }, { 0.96f, 0.98f, 1.00f }, 1.95f, (tilt > 0.0f) ? -0.08f : 0.08f);
                        }
                    }
                }
                // Rank-S Overdrive crisp mini-laser flash on regular combo strikes
                else if (curCombo >= 30u && ctx.SpatialRiftPass)
                {
                    const Engine::f32 tilt = (m_comboStepIndex % 2 == 0) ? 0.28f : -0.28f;
                    ctx.SpatialRiftPass->SpawnRift(
                        ic, { right.X * 0.95f, tilt, right.Z * 0.95f },
                        3.0f, 0.22f, 0.18f,
                        { 1.00f, 0.84f, 0.30f }, { 0.16f, 0.90f, 1.00f }, 1.80f, 0.06f);
                }
            }
        }

        if (!emittedTrailThisFrame && m_trailWasEmitting)
        {
            ctx.TrailPass.EndCurrentTrail();
        }
        m_trailWasEmitting = emittedTrailThisFrame;
    }

    void PlayerBase::UpdateDataDrivenPlayer(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();

        const bool rawAttackPress = ctx.AllowPlayerControl && (ctx.Input.IsKeyTriggered('J') ||
            (ctx.AllowAttackClick && (ctx.Input.IsActionTriggered("LightAttack", VK_LBUTTON) ||
                                      ctx.Input.IsMouseTriggered(System::Platform::MouseButton::Left))));
        const bool rawJumpPress  = ctx.AllowPlayerControl && ctx.Input.IsActionTriggered("Jump", VK_SPACE);
        const bool rawUltPress   = ctx.AllowPlayerControl && (ctx.Input.IsActionTriggered("Ultimate", 'R') || ctx.Input.IsActionTriggered("Ult", 'R'));
        const bool rawDodgePress = ctx.AllowPlayerControl && (ctx.Input.IsActionTriggered("Dodge", VK_SHIFT) || ctx.RmbQuickTapDodge);

        if (rawDodgePress)
        {
            if (m_dodgeCharges <= 0)
            {
                ctx.AudioManager.PlayCue("DodgeEmpty");
            }
            m_dodgeBufferTimer = pCfg.InputBufferDodgeSec;
        }
        if (rawAttackPress)
        {
            m_attackBufferTimer = pCfg.InputBufferAttackSec;
            if (m_dataActionActive) m_comboNextQueued = true;
        }
        if (rawJumpPress) m_jumpBufferTimer = pCfg.InputBufferJumpSec;
        if (rawUltPress)  m_ultBufferTimer = pCfg.InputBufferUltSec;

        Engine::f32 moveForward = 0.0f;
        Engine::f32 moveRight = 0.0f;
        if (ctx.AllowPlayerControl)
        {
            if (ctx.Input.IsActionDown("MoveForward", 'W'))  moveForward += 1.0f;
            if (ctx.Input.IsActionDown("MoveBackward", 'S')) moveForward -= 1.0f;
            if (ctx.Input.IsActionDown("MoveRight", 'D'))    moveRight += 1.0f;
            if (ctx.Input.IsActionDown("MoveLeft", 'A'))     moveRight -= 1.0f;
        }
        ctx.HasMoveInput = (moveForward != 0.0f || moveRight != 0.0f);
        if (ctx.HasMoveInput)
        {
            const Engine::f32 sinY = std::sin(ctx.CamYaw);
            const Engine::f32 cosY = std::cos(ctx.CamYaw);
            const Engine::f32 dx = sinY * moveForward + cosY * moveRight;
            const Engine::f32 dz = cosY * moveForward - sinY * moveRight;
            const Engine::f32 len = std::sqrt(dx * dx + dz * dz);
            if (len > 1e-5f) ctx.CamRelMoveDir = { dx / len, 0.0f, dz / len };
        }

        if (m_ultActive)
        {
            UpdateUltExecution(ctx);
            return;
        }

        const Engine::f32 activeActionFrame = m_dataActionActive
            ? ctx.Player.Animator.GetCurrentFrame(static_cast<Engine::f32>(std::max(1, m_activeDataAction.Timeline.FrameRate)))
            : 0.0f;
        const bool canCancelHitReactForEvade = (!m_dataHitReactActive) || (m_hitReactElapsed >= pCfg.HitReactEvadeCancelSec);
        const bool canCancelHitReactForAction = (!m_dataHitReactActive) || (m_hitReactElapsed >= pCfg.HitReactActionCancelSec);
        const bool canDashCancelAttack = (!m_dataActionActive) || (activeActionFrame >= pCfg.DashCancelMinFrame);

        if (TryTriggerUlt(ctx, canCancelHitReactForEvade))
        {
            return;
        }

        // Stylish Switch Slash: weapon swap inside an attack's cancel window chains into a dashing switch strike
        if (m_pendingSwitchSlash)
        {
            m_pendingSwitchSlash = false;
            const std::string swActId = (m_equippedWeapon && !m_equippedWeapon->GetDashAttackAction().empty())
                ? m_equippedWeapon->GetDashAttackAction()
                : ResolveComboActionId(0, ctx.PlayerArch->ComboActions);
            const auto* swAct = ctx.FindActionById(swActId);
            if (!swAct && !ctx.PlayerArch->ComboActions.empty())
            {
                swAct = ctx.FindActionById(ctx.PlayerArch->ComboActions[0]);
            }
            if (swAct)
            {
                if (ctx.GhostTrailPass)
                {
                    const bool isDual = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
                    ctx.GhostTrailPass->CaptureEntity(
                        ctx.Player,
                        isDual ? System::Math::Vector3{ 1.00f, 0.78f, 0.24f } : System::Math::Vector3{ 0.18f, 0.88f, 1.00f },
                        0.32f);
                }
                m_comboStepIndex = 0;
                m_tutSwitchSlashUsed = true;
                StartDataAction(ctx, *swAct, "SWITCH SLASH", false, true);
                m_isSwitchSlashAttack = true;
                m_gameCamera.TriggerFovKick(-2.5f, 0.16f);
                ctx.Camera.AddRollKick(1.6f, 0.18f);
                ctx.Combat.PushCalloutPopup(
                    { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 2.3f, ctx.Player.Transform.Position.Z },
                    "SWITCH SLASH!", true);
                m_gameCamera.TriggerFovKick(-3.0f, 0.16f);
                ctx.Camera.AddRollKick(1.6f, 0.18f);
            }
        }

        // Airborne Plunge Attack (LMB while jumping triggers high-speed diving slam, gated by cooldown)
        if (m_isJumping && !m_isPlunging && !m_dataDodgeActive &&
            m_jumpElapsed >= pCfg.PlungeMinAirTimeSec &&
            m_attackBufferTimer > 0.0f)
        {
            m_attackBufferTimer = 0.0f;
            if (m_plungeCooldownTimer <= 0.0f)
            {
                m_isPlunging = true;
                m_plungeCooldownTimer = std::max(0.5f, pCfg.PlungeCooldownSec);
                m_verticalVelocity = std::min(m_verticalVelocity, -20.0f);
                m_dataStateLabel = "PLUNGE SLASH";
                if (m_equippedWeapon)
                {
                    if (const auto* plungeAct = ctx.FindActionById(m_equippedWeapon->GetHeavyAttackAction()))
                    {
                        ctx.Player.Animator.CrossFadeTo(plungeAct->ClipName, 0.06f, false, 0.0f);
                    }
                }
                ctx.AudioManager.PlayCue("Dash", 0.90f, 0.85f);
            }
            else
            {
                ctx.AudioManager.PlayCue("DodgeEmpty", 0.55f, 1.15f);
            }
        }

        if (!TryTriggerDodge(ctx, canDashCancelAttack, canCancelHitReactForEvade))
        {
            if (!TryTriggerAttack(ctx, canCancelHitReactForEvade, canCancelHitReactForAction))
            {
                TryTriggerJump(ctx, activeActionFrame, canCancelHitReactForAction);
            }
        }

        const bool canMove = ctx.AllowPlayerControl && !m_dataActionActive && !m_dataHitReactActive && !m_dataDodgeActive;
        if (!ctx.HasMoveInput || m_dataActionActive || m_dataHitReactActive || m_isJumping)
        {
            m_isSprinting = false;
        }
        else if (canMove && ctx.Input.IsActionDown("Sprint", VK_SHIFT) && !m_dataDodgeActive)
        {
            m_isSprinting = true;
        }
        if (canMove && ctx.HasMoveInput)
        {
            const Engine::f32 baseSpd = m_isSprinting
                ? std::max(ctx.PlayerArch->MoveSpeed, ctx.PlayerArch->SprintSpeed)
                : ctx.PlayerArch->MoveSpeed;
            const Engine::f32 speed = m_isJumping ? (ctx.PlayerArch->MoveSpeed * pCfg.AirMoveSpeedMultiplier) : baseSpd;
            const Engine::f32 moveDt = ctx.DeltaTimeSec * ctx.Player.Animator.TimeScale;
            CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, ctx.CamRelMoveDir.X, ctx.CamRelMoveDir.Z, speed, moveDt);
            CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(ctx.CamRelMoveDir.X, ctx.CamRelMoveDir.Z), pCfg.TurnSpeedMove, moveDt);

            if (!m_isJumping)
            {
                m_footstepTimer -= moveDt;
                if (m_footstepTimer <= 0.0f)
                {
                    m_footstepTimer = m_isSprinting ? 0.24f : 0.33f;
                    ctx.AudioManager.PlayCue("Footstep", m_isSprinting ? 1.15f : 0.88f, m_isSprinting ? 1.08f : 0.96f);
                    if (m_isSprinting)
                    {
                        ctx.ParticlePass.SpawnEffect(
                            pCfg.VfxDodgeDust,
                            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.08f, ctx.Player.Transform.Position.Z },
                            { -ctx.CamRelMoveDir.X, 0.35f, -ctx.CamRelMoveDir.Z }, 0.48f);
                    }
                }
            }
        }
        else
        {
            m_footstepTimer = 0.08f;
        }

        Engine::f32 speedMult = 1.0f;
        Engine::f32 animStepDt = ctx.DeltaTimeSec;
        if (m_dataActionActive)
        {
            speedMult = std::max(0.2f, m_activeDataAction.PlaybackSpeed) *
                        m_activeWeaponSpeedScale *
                        (m_isFlashCounterAttack ? pCfg.FlashCounterAnimSpeedMultiplier : 1.0f);
        }
        else if (m_dataDodgeActive)
        {
            animStepDt = ctx.UnscaledDeltaTimeSec;
        }
        else if (m_isSprinting)
        {
            speedMult = 1.24f;
        }
        const auto* curClip = ctx.PlayerMesh->FindAnimationClip(ctx.Player.Animator.ActiveClipName);
        const bool clipFinished = ctx.Player.Animator.AdvanceTime(animStepDt * speedMult, curClip);

        if (m_dataDodgeActive)
        {
            UpdateActiveDodge(ctx);
        }

        if (m_isJumping)
        {
            UpdateJumpPhysics(ctx);
        }
        else if (m_dataHitReactActive)
        {
            m_hitReactElapsed += ctx.UnscaledDeltaTimeSec;
            if (clipFinished || (m_hitReactElapsed >= pCfg.HitReactActionCancelSec && ctx.HasMoveInput))
            {
                m_dataHitReactActive = false;
                m_hitReactElapsed = 0.0f;
                m_dataStateLabel = ctx.HasMoveInput ? "RUN" : "IDLE";
            }
        }
        else if (m_dataActionActive)
        {
            UpdateActiveActionState(ctx, clipFinished);
        }
        else if (!m_dataDodgeActive)
        {
            const std::string& desiredClip = ctx.HasMoveInput ? ctx.PlayerArch->Clips.Run : ctx.PlayerArch->Clips.Idle;
            m_dataStateLabel = ctx.HasMoveInput ? "RUN" : "IDLE";
            if (ctx.Player.Animator.ActiveClipName != desiredClip)
            {
                ctx.Player.Animator.CrossFadeTo(desiredClip, 0.07f, true, 0.0f);
            }
        }

        ApplyStandoffGuard(ctx.World, ctx.Player, ctx.DeltaTimeSec);
        if (!m_isJumping)
        {
            CharacterBase::SnapToGround(ctx.World, ctx.MeshLibrary, ctx.Player, ctx.DeltaTimeSec);
        }
        ctx.World.UpdateTransforms();

        const auto* evalClip = ctx.PlayerMesh->FindAnimationClip(ctx.Player.Animator.ActiveClipName);
        ctx.Player.Animator.EvaluatePose(ctx.PlayerMesh->GetSkeleton(), evalClip);

        ProcessActiveActionNotifies(ctx);
    }

    void PlayerBase::UpdateLegacyProceduralPlayer(
        FrameContext& ctx,
        const Engine::Animation::AnimationClipTimeline& slash01Timeline)
    {
        const auto& pCfg = GetConfig();
        bool staminaConsumedThisFrame = false;

        const bool triggerAttack = ctx.AllowPlayerControl && (ctx.Input.IsKeyTriggered(VK_SPACE) ||
            (ctx.AllowAttackClick && ctx.Input.IsMouseTriggered(System::Platform::MouseButton::Left)));
        if (triggerAttack && ctx.Player.Combat.CurrentStamina >= m_masterData.AttackStaminaCost * 0.5f)
        {
            m_stateMachine.QueueAttackInput();
        }

        Engine::f32 moveForward = 0.0f;
        Engine::f32 moveRight = 0.0f;
        if (ctx.AllowPlayerControl && !m_stateMachine.IsActionLocked())
        {
            if (ctx.Input.IsKeyDown('W')) moveForward += 1.0f;
            if (ctx.Input.IsKeyDown('S')) moveForward -= 1.0f;
            if (ctx.Input.IsKeyDown('D')) moveRight += 1.0f;
            if (ctx.Input.IsKeyDown('A')) moveRight -= 1.0f;
        }

        const bool isMoving = (moveForward != 0.0f || moveRight != 0.0f);
        if (isMoving)
        {
            const Engine::f32 sinY = std::sin(ctx.CamYaw);
            const Engine::f32 cosY = std::cos(ctx.CamYaw);
            Engine::f32 dirX = sinY * moveForward + cosY * moveRight;
            Engine::f32 dirZ = cosY * moveForward - sinY * moveRight;
            const Engine::f32 len = std::sqrt(dirX * dirX + dirZ * dirZ);
            if (len > 1e-5f)
            {
                dirX /= len;
                dirZ /= len;
                const bool sprinting = ctx.Input.IsKeyDown(VK_SHIFT) && ctx.Player.Combat.CurrentStamina > 2.0f;
                const Engine::f32 speed = sprinting ? m_masterData.SprintSpeed : m_masterData.MoveSpeed;
                if (sprinting)
                {
                    ctx.Player.Combat.CurrentStamina = std::max(0.0f, ctx.Player.Combat.CurrentStamina - m_masterData.SprintStaminaPerSec * ctx.DeltaTimeSec);
                    staminaConsumedThisFrame = true;
                }
                const Engine::f32 moveDt = ctx.DeltaTimeSec * ctx.Player.Animator.TimeScale;
                CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, dirX, dirZ, speed, moveDt);
                CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(dirX, dirZ), 12.0f, moveDt);
            }
        }

        if (ctx.AllowPlayerControl && ctx.Input.IsKeyTriggered('C') &&
            m_dodgeCooldown <= 0.0f && !m_stateMachine.IsActionLocked() &&
            ctx.Player.Combat.CurrentStamina >= m_masterData.DodgeStaminaCost)
        {
            m_dodgeCooldown = 0.50f;
            ctx.Player.Combat.CurrentStamina = std::max(0.0f, ctx.Player.Combat.CurrentStamina - m_masterData.DodgeStaminaCost);
            ctx.Player.Combat.InvincibleTimer = m_masterData.DodgeInvincibleSec;
            staminaConsumedThisFrame = true;

            const auto fwd = ctx.Player.Transform.GetForward();
            ctx.Player.Combat.KnockbackVelocity = { fwd.X * m_masterData.DodgeSpeed, 0.0f, fwd.Z * m_masterData.DodgeSpeed };
            ctx.AudioManager.PlayCue("Dash");
            ctx.ParticlePass.SpawnEffect(
                pCfg.VfxDodgeDust,
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 0.15f, ctx.Player.Transform.Position.Z },
                { -fwd.X, 0.4f, -fwd.Z });
        }

        bool clipFinished = false;
        if (ctx.PlayerMesh && ctx.PlayerMesh->GetSkeleton().HasBones())
        {
            const auto* currentClip = ctx.PlayerMesh->FindAnimationClip(ctx.Player.Animator.ActiveClipName);
            clipFinished = ctx.Player.Animator.AdvanceTime(ctx.DeltaTimeSec, currentClip);
        }

        if (m_stateMachine.Update(ctx.DeltaTimeSec, isMoving, clipFinished, ctx.Player.Animator))
        {
            m_notifySystem.ResetState();
            ctx.TrailPass.EndCurrentTrail();
            m_trailWasEmitting = false;
            ctx.Player.Combat.CurrentStamina = std::max(0.0f, ctx.Player.Combat.CurrentStamina - m_masterData.AttackStaminaCost);
            staminaConsumedThisFrame = true;

            if (ctx.LockedTarget)
            {
                const Engine::f32 dx = ctx.LockedTarget->Transform.Position.X - ctx.Player.Transform.Position.X;
                const Engine::f32 dz = ctx.LockedTarget->Transform.Position.Z - ctx.Player.Transform.Position.Z;
                if (dx * dx + dz * dz > 0.01f) CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(dx, dz), 0.0f, 0.0f);
            }
        }

        if (!staminaConsumedThisFrame && !m_stateMachine.IsAttacking())
        {
            ctx.Player.Combat.CurrentStamina = std::min(
                ctx.Player.Combat.MaxStamina,
                ctx.Player.Combat.CurrentStamina + m_masterData.StaminaRegenPerSec * ctx.DeltaTimeSec);
        }

        ctx.World.UpdateTransforms();

        bool emittedTrailThisFrame = false;
        if (ctx.PlayerMesh && ctx.PlayerMesh->GetSkeleton().HasBones())
        {
            const auto* activeClip = ctx.PlayerMesh->FindAnimationClip(ctx.Player.Animator.ActiveClipName);
            ctx.Player.Animator.EvaluatePose(ctx.PlayerMesh->GetSkeleton(), activeClip);

            if (m_stateMachine.IsAttacking())
            {
                const auto& activeTimeline = (m_stateMachine.GetState() == Engine::Animation::CombatAnimState::Slash02)
                    ? m_slash02Timeline
                    : slash01Timeline;
                const Engine::f32 currentFrame = ctx.Player.Animator.GetCurrentFrame(static_cast<Engine::f32>(activeTimeline.FrameRate));

                m_notifySystem.UpdateRuntimeNotifies(
                    activeTimeline, ctx.PlayerMesh->GetSkeleton(), ctx.Player.Animator, ctx.Player.Transform.WorldMatrix, currentFrame);

                for (const auto& vfx : m_notifySystem.GetTriggeredVFXThisFrame())
                {
                    ctx.ParticlePass.SpawnEffect(vfx.AssetPath, vfx.WorldPosition, vfx.Direction);
                }
                for (const auto& trail : m_notifySystem.GetActiveWeaponTrailsThisFrame())
                {
                    ctx.TrailPass.AddSample(trail.SwordBaseWS, trail.SwordTipWS, trail.Color, trail.EmissiveIntensity, trail.WidthScale, 0.24f);
                    emittedTrailThisFrame = true;
                }
                for (const auto& aud : m_notifySystem.GetTriggeredAudioThisFrame())
                {
                    const Engine::f32 pitch = (m_stateMachine.GetState() == Engine::Animation::CombatAnimState::Slash02) ? 1.15f : 1.0f;
                    ctx.AudioManager.PlaySE(aud.AssetPath, aud.Volume, pitch);
                }
                if (ctx.ShowDebugHitBoxes)
                {
                    const System::Math::Vector4 activeRed{ 1.0f, 0.12f, 0.12f, 1.0f };
                    for (const auto& hb : m_notifySystem.GetActiveRuntimeHitBoxes())
                    {
                        CharacterBase::DebugDrawHitBoxVolume(ctx.DebugPass, hb, activeRed, 20);
                    }
                }

                ctx.Combat.ProcessAttackerHitBoxes(
                    ctx.Player, m_stateMachine.GetAttackSwingId(), m_notifySystem.GetActiveRuntimeHitBoxes(),
                    ctx.World, ctx.Camera, ctx.ParticlePass, ctx.AudioManager, nullptr, 1.0f, ctx.BattleRecord);
            }
        }

        if (!emittedTrailThisFrame && m_trailWasEmitting)
        {
            ctx.TrailPass.EndCurrentTrail();
        }
        m_trailWasEmitting = emittedTrailThisFrame;
    }
} // namespace Game