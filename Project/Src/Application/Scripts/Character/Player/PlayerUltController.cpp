#include "Application/Scripts/Character/Player/PlayerFrameContext.h"
#include "Engine/Physics/CollisionSystem.h"
#include "System/Core/Logger.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Game
{
    void PlayerBase::UpdateUltExecution(FrameContext& ctx)
    {
        const auto& pCfg = GetConfig();
        const Engine::f32 ultDt = ctx.DeltaTimeSec * ctx.Player.Animator.TimeScale;
        m_ultTimer += ultDt;
        const Engine::f32 kChargeDur = pCfg.UltChargeDurationSec;
        const Engine::f32 kDashDur   = pCfg.UltDashDurationSec;
        const Engine::f32 kDashDist  = m_ultActualDashDist;
        const Engine::f32 kTotalDur  = pCfg.UltTotalDurationSec;

        if (m_ultTimer >= kChargeDur && !m_ultDashStarted)
        {
            m_ultDashStarted = true;
            ctx.AudioManager.PlayCue("UltDash");
            if (ctx.ArcBoltPass)
            {
                const System::Math::Vector3 pStart{ m_ultStartPos.X, m_ultStartPos.Y + 1.05f, m_ultStartPos.Z };
                const System::Math::Vector3 pEnd{
                    m_ultStartPos.X + m_ultDashDir.X * kDashDist,
                    m_ultStartPos.Y + 1.05f,
                    m_ultStartPos.Z + m_ultDashDir.Z * kDashDist
                };
                ctx.ArcBoltPass->SpawnBolt(pStart, pEnd, pCfg.UltBoltPrimaryColor, 0.72f, 0.42f);
                ctx.ArcBoltPass->SpawnBolt(pStart, pEnd, pCfg.UltBoltSecondaryColor, 0.48f, 0.36f);
            }
        }

        // Phase 2: High-speed flash-dash with rapid multi-hit slashes
        if (m_ultTimer >= kChargeDur && m_ultTimer < (kChargeDur + kDashDur))
        {
            m_ghostCaptureTimer += ultDt;
            if (ctx.GhostTrailPass && m_ghostCaptureTimer >= pCfg.UltGhostCaptureIntervalSec)
            {
                m_ghostCaptureTimer = 0.0f;
                ctx.GhostTrailPass->CaptureEntity(ctx.Player, pCfg.UltGhostColor, pCfg.UltGhostDurationSec);
            }
            const Engine::f32 stepSpeed = kDashDist / std::max(0.01f, kDashDur);
            CharacterBase::MoveHorizontalWithCollision(ctx.World, ctx.Player, m_ultDashDir.X, m_ultDashDir.Z, stepSpeed, ultDt);

            m_ultMultiHitTimer += ultDt;
            if (m_ultMultiHitTimer >= pCfg.UltMultiHitIntervalSec)
            {
                m_ultMultiHitTimer = 0.0f;
                const Engine::f32 rSq = pCfg.UltMultiHitRadius * pCfg.UltMultiHitRadius;
                for (auto& enemy : ctx.World.GetEntities())
                {
                    if (!enemy.Active || !enemy.Combat.IsAlive() || enemy.Combat.Team != Engine::Scene::CombatTeam::Enemy) continue;
                    const System::Math::Vector3 hitPos = enemy.Combat.WeakPointActive ? enemy.Combat.WeakPointPosition : enemy.Transform.Position;
                    const Engine::f32 dx = hitPos.X - ctx.Player.Transform.Position.X;
                    const Engine::f32 dy = std::abs(hitPos.Y - ctx.Player.Transform.Position.Y);
                    const Engine::f32 dz = hitPos.Z - ctx.Player.Transform.Position.Z;
                    if (dy <= pCfg.UltMultiHitHeight && (dx * dx + dz * dz) <= rSq)
                    {
                        ctx.Combat.ApplyDirectDamage(
                            ctx.Player, enemy, pCfg.UltMultiHitDamage, pCfg.UltMultiHitKnockback,
                            pCfg.UltMultiHitStopSec, false, ctx.World, ctx.Camera,
                            ctx.ParticlePass, ctx.AudioManager, ctx.BattleRecord);
                    }
                }
            }
        }

        // Phase 3: Finisher explosion shockwave
        if (m_ultTimer >= (kChargeDur + kDashDur * 0.9f) && !m_ultFinishDone)
        {
            m_ultFinishDone = true;
            m_ultFinishJuicePulse = true;
            ctx.AudioManager.PlayCue("UltFinish");
            ctx.Camera.AddShake(pCfg.UltFinisherShake.Amplitude, pCfg.UltFinisherShake.Duration);
            ctx.Camera.AddRollKick(-3.2f, 0.30f);
            m_gameCamera.TriggerFovKick(-6.5f, 0.28f);
            // ULT Finisher: High-Speed Cyber Iaido Optical Lattice — 9 razor-thin white-cyan/gold laser cuts!
            if (ctx.GhostTrailPass)
            {
                ctx.GhostTrailPass->CaptureEntity(ctx.Player, { 0.16f, 0.92f, 1.00f }, 0.54f);
            }
            m_hasPendingLightPulse = true;
            m_pendingLightPulse = {
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 2.0f, ctx.Player.Transform.Position.Z },
                { 0.18f, 0.92f, 1.00f }, 24.0f, 15.0f, 0.48f
            };
            if (ctx.SpatialRiftPass)
            {
                const System::Math::Vector3 cageC{
                    ctx.Player.Transform.Position.X,
                    ctx.Player.Transform.Position.Y + 1.85f,
                    ctx.Player.Transform.Position.Z
                };
                constexpr int kCutCount = 9;
                for (int s = 0; s < kCutCount; ++s)
                {
                    const Engine::f32 angle = static_cast<Engine::f32>(s) * (2.0f * std::numbers::pi_v<Engine::f32> / static_cast<Engine::f32>(kCutCount));
                    const Engine::f32 orbitR = 1.80f + static_cast<Engine::f32>(s % 3) * 0.72f;
                    const Engine::f32 heightOff = -0.35f + static_cast<Engine::f32>((s * 3) % 5) * 0.38f;
                    const System::Math::Vector3 rCenter{
                        cageC.X + std::cos(angle) * orbitR,
                        std::max(0.75f, cageC.Y + heightOff),
                        cageC.Z + std::sin(angle) * orbitR
                    };
                    const Engine::f32 pitch = ((s % 2 == 0) ? 0.44f : -0.40f) + static_cast<Engine::f32>((s % 3) - 1) * 0.14f;
                    const System::Math::Vector3 slashDir{
                        -std::sin(angle + 0.30f),
                        pitch,
                        std::cos(angle + 0.30f)
                    };
                    // Strict EIDOLON // SEVER palette: Ice-Cyan, Pure Optical White, Tactical Gold (NO fantasy purple!)
                    const bool goldAccent = (s % 3 == 2);
                    const System::Math::Vector3 colA = goldAccent
                        ? System::Math::Vector3{ 1.00f, 0.80f, 0.24f }
                        : System::Math::Vector3{ 0.14f, 0.92f, 1.00f };
                    const System::Math::Vector3 colB = goldAccent
                        ? System::Math::Vector3{ 0.96f, 0.99f, 1.00f }
                        : System::Math::Vector3{ 1.00f, 0.84f, 0.32f };
                    const Engine::f32 len = 6.8f + static_cast<Engine::f32>(s % 3) * 1.2f;
                    const Engine::f32 wid = 0.36f + static_cast<Engine::f32>(s % 2) * 0.10f;
                    const Engine::f32 dur = 0.40f + static_cast<Engine::f32>(s % 4) * 0.045f;
                    const Engine::f32 curve = (s % 2 == 0) ? 0.08f : -0.07f;
                    ctx.SpatialRiftPass->SpawnRift(rCenter, slashDir, len, wid, dur, colA, colB, 2.55f, curve);
                }
            }
            ctx.ParticlePass.SpawnEffect(
                pCfg.UltVfxHitPath,
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.55f, ctx.Player.Transform.Position.Z },
                { 0.0f, 1.0f, 0.0f }, 2.05f);
            ctx.ParticlePass.SpawnEffect(
                "Assets/VFX/Hit_PlayerCounterBreak.json",
                { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.85f, ctx.Player.Transform.Position.Z },
                { 0.0f, 1.0f, 0.0f }, 1.75f);

            const Engine::f32 finRSq = pCfg.UltFinisherRadius * pCfg.UltFinisherRadius;
            for (auto& enemy : ctx.World.GetEntities())
            {
                if (!enemy.Active || !enemy.Combat.IsAlive() || enemy.Combat.Team != Engine::Scene::CombatTeam::Enemy) continue;
                const System::Math::Vector3 hitPos = enemy.Combat.WeakPointActive ? enemy.Combat.WeakPointPosition : enemy.Transform.Position;
                const Engine::f32 dx = hitPos.X - ctx.Player.Transform.Position.X;
                const Engine::f32 dy = std::abs(hitPos.Y - ctx.Player.Transform.Position.Y);
                const Engine::f32 dz = hitPos.Z - ctx.Player.Transform.Position.Z;
                if (dy <= pCfg.UltFinisherHeight && (dx * dx + dz * dz) <= finRSq)
                {
                    ctx.Combat.ApplyDirectDamage(
                        ctx.Player, enemy, pCfg.UltFinisherDamage, pCfg.UltFinisherKnockback,
                        pCfg.UltFinisherHitStopSec, true, ctx.World, ctx.Camera,
                        ctx.ParticlePass, ctx.AudioManager, ctx.BattleRecord);
                }
            }
        }

        const auto* ultClip = ctx.PlayerMesh->FindAnimationClip(ctx.Player.Animator.ActiveClipName);
        const bool ultClipDone = ctx.Player.Animator.AdvanceTime(ctx.DeltaTimeSec * 1.05f, ultClip);
        CharacterBase::SnapToGround(ctx.World, ctx.MeshLibrary, ctx.Player, ctx.DeltaTimeSec);
        ctx.World.UpdateTransforms();
        ctx.Player.Animator.EvaluatePose(ctx.PlayerMesh->GetSkeleton(), ultClip);

        bool emittedTrail = false;
        if (m_ultTimer >= kChargeDur && m_ultTimer <= (kChargeDur + kDashDur + 0.15f))
        {
            System::Math::Vector3 baseWS{}, tipWS{};
            if (CharacterBase::ComputeWeaponTrailPoints(ctx.Player, ctx.PlayerArch, ctx.MeshLibrary, baseWS, tipWS))
            {
                ctx.TrailPass.AddSample(baseWS, tipWS, pCfg.UltTrailColor, pCfg.UltTrailEmissive, pCfg.UltTrailWidth, pCfg.UltTrailLifetimeSec);
                emittedTrail = true;
            }
        }
        if (!emittedTrail && m_trailWasEmitting) ctx.TrailPass.EndCurrentTrail();
        m_trailWasEmitting = emittedTrail;

        if (m_ultTimer >= kTotalDur || ultClipDone)
        {
            m_ultActive = false;
            m_dataStateLabel = "IDLE";
            ctx.TrailPass.EndCurrentTrail();
            m_trailWasEmitting = false;
        }
    }

    bool PlayerBase::TryTriggerUlt(FrameContext& ctx, bool canCancelHitReactForEvade)
    {
        if (m_ultBufferTimer <= 0.0f || m_ultPoints < 1.0f || !canCancelHitReactForEvade)
        {
            return false;
        }

        const auto& pCfg = GetConfig();
        m_ultBufferTimer = 0.0f;
        m_dodgeBufferTimer = 0.0f;
        m_attackBufferTimer = 0.0f;
        m_jumpBufferTimer = 0.0f;
        m_ultPoints = 0.0f;
        m_ultReadyNotified = false;
        m_ultActive = true;
        m_ultTimer = 0.0f;
        m_ultMultiHitTimer = 0.0f;
        m_ultDashStarted = false;
        m_ultFinishDone = false;
        m_dataActionActive = false;
        m_dataHitReactActive = false;
        m_dataDodgeActive = false;
        m_dodgeIsAirborne = false;
        m_isJumping = false;
        m_verticalVelocity = 0.0f;
        m_dataStateLabel = "ULT";
        ctx.Player.Combat.HitStopTimer = 0.0f;
        ctx.Player.Animator.TimeScale = 1.0f;
        ctx.Player.Combat.InvincibleTimer = pCfg.UltInvincibleSec;
        ctx.Player.Combat.KnockbackVelocity = { 0.0f, 0.0f, 0.0f };

        m_ultStartPos = ctx.Player.Transform.Position;
        m_ultActualDashDist = pCfg.UltDashDistance;
        if (ctx.LockedTarget)
        {
            const System::Math::Vector3 tgtPos = ctx.LockedTarget->Combat.WeakPointActive
                ? ctx.LockedTarget->Combat.WeakPointPosition
                : ctx.LockedTarget->Transform.Position;
            const Engine::f32 dx = tgtPos.X - ctx.Player.Transform.Position.X;
            const Engine::f32 dz = tgtPos.Z - ctx.Player.Transform.Position.Z;
            const Engine::f32 len = std::sqrt(dx * dx + dz * dz);
            if (len > 0.05f)
            {
                m_ultDashDir = { dx / len, 0.0f, dz / len };
                CharacterBase::RotateTowardYaw(ctx.Player, std::atan2(m_ultDashDir.X, m_ultDashDir.Z), 0.0f, 0.0f);
                // Stop slightly behind target so finisher shockwave lands cleanly instead of overshooting
                m_ultActualDashDist = std::clamp(len + 2.2f, 4.0f, pCfg.UltDashDistance);
            }
            else
            {
                m_ultDashDir = ctx.Player.Transform.GetForward();
            }
        }
        else
        {
            m_ultDashDir = ctx.Player.Transform.GetForward();
        }
        m_ultDashDir.Y = 0.0f;
        m_ultUsedThisSession = true;
        ctx.Player.Animator.CrossFadeTo(ctx.PlayerArch->Clips.Ult, 0.08f, false, 0.0f);
        m_gameCamera.TriggerUltMode(pCfg.UltTotalDurationSec, m_ultStartPos, m_ultDashDir, ctx.Camera);
        ctx.AudioManager.PlayCue("UltStart");
        ctx.Camera.AddRollKick(1.8f, 0.24f);
        m_hasPendingLightPulse = true;
        m_pendingLightPulse = {
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.15f, ctx.Player.Transform.Position.Z },
            { 0.22f, 0.82f, 1.00f }, 12.0f, 8.0f, 0.34f
        };
        ctx.ParticlePass.SpawnEffect(
            pCfg.UltVfxHitPath,
            { ctx.Player.Transform.Position.X, ctx.Player.Transform.Position.Y + 1.0f, ctx.Player.Transform.Position.Z },
            { 0.0f, 1.0f, 0.0f }, 1.05f);
        return true;
    }
} // namespace Game