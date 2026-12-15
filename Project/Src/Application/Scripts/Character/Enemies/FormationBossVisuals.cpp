#include "Application/Scripts/Character/Enemies/FormationBossController.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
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

        System::Math::Vector3 ComputeFormationShapeOffset(
            const Engine::Animation::FormationAttackDesc& desc,
            Engine::i32 localIdx,
            Engine::i32 attackPool,
            Engine::f32 handScale,
            Engine::f32 t,
            const System::Math::Vector3& R,
            const System::Math::Vector3& F,
            const System::Math::Vector3& handWorldPos,
            const System::Math::Vector3& handSecondaryPos) noexcept
        {
            constexpr Engine::f32 kPi = std::numbers::pi_v<Engine::f32>;
            constexpr Engine::f32 kTwoPi = 2.0f * kPi;
            constexpr Engine::f32 kGoldenAngleRad = 2.39996323f;

            const Engine::f32 u = static_cast<Engine::f32>(localIdx) / static_cast<Engine::f32>(std::max<Engine::i32>(1, attackPool));
            const Engine::f32 h1 = HashFloat(localIdx * 7 + 1);
            const Engine::f32 h2 = HashFloat(localIdx * 7 + 2);
            const Engine::f32 h3 = HashFloat(localIdx * 7 + 3);
            const Engine::f32 s = handScale * desc.ParticleScale;

            auto combine = [&](Engine::f32 rx, Engine::f32 uy, Engine::f32 fz) noexcept -> System::Math::Vector3
            {
                return {
                    (R.X * rx + F.X * fz) * s,
                    uy * s,
                    (R.Z * rx + F.Z * fz) * s
                };
            };

            switch (desc.Shape)
            {
            case Engine::Animation::FormationShape::SweepPalm:
                return combine((h1 - 0.5f) * 4.2f, (h2 - 0.5f) * 1.4f, (h3 - 0.5f) * 1.8f);

            case Engine::Animation::FormationShape::TwinHands:
            {
                const System::Math::Vector3 off = combine((h3 - 0.5f) * 0.7f, (h1 - 0.5f) * 2.8f, (h2 - 0.5f) * 2.6f);
                if (localIdx % 2 == 1)
                {
                    return {
                        (handSecondaryPos.X - handWorldPos.X) + off.X,
                        (handSecondaryPos.Y - handWorldPos.Y) + off.Y,
                        (handSecondaryPos.Z - handWorldPos.Z) + off.Z
                    };
                }
                return off;
            }

            case Engine::Animation::FormationShape::DrillFist:
            {
                const Engine::f32 axial = (u - 0.35f) * 4.6f;
                const Engine::f32 taper = std::max(0.15f, 1.0f - std::max(0.0f, axial) / 3.2f);
                const Engine::f32 ang = h1 * kTwoPi + t * 14.0f;
                const Engine::f32 rad = (0.35f + 1.05f * h2) * taper;
                return combine(std::cos(ang) * rad, std::sin(ang) * rad, axial);
            }

            case Engine::Animation::FormationShape::GreatSword:
                if (u < 0.76f)
                {
                    const Engine::f32 len = (u / 0.76f) * 6.2f - 1.2f;
                    const Engine::f32 width = (1.0f - (u / 0.76f) * 0.65f) * (h1 - 0.5f) * 1.35f;
                    return combine((h2 - 0.5f) * 0.35f, len, width);
                }
                if (u < 0.90f)
                {
                    return combine((h2 - 0.5f) * 0.55f, -1.2f, (h1 - 0.5f) * 2.6f);
                }
                return combine((h3 - 0.5f) * 0.35f, -1.4f - h2 * 1.4f, (h1 - 0.5f) * 0.35f);

            case Engine::Animation::FormationShape::TripleClaw:
            {
                const Engine::i32 clawIdx = localIdx % 3;
                const Engine::f32 lateral = (static_cast<Engine::f32>(clawIdx) - 1.0f) * 1.15f;
                const Engine::f32 y = (1.0f - u) * 2.2f - 0.8f;
                const Engine::f32 fwd = std::sin(u * kPi) * 1.4f;
                return combine(lateral + (h1 - 0.5f) * 0.28f, y, fwd + (h2 - 0.5f) * 0.35f);
            }

            case Engine::Animation::FormationShape::MultiPillar:
            {
                const Engine::i32 pCount = std::max<Engine::i32>(1, static_cast<Engine::i32>(desc.PillarCount));
                const Engine::i32 pillarIdx = localIdx % pCount;
                System::Math::Vector3 pillarBase{ 0.0f, 0.0f, 0.0f };
                if (pillarIdx > 0 && pCount > 1)
                {
                    const Engine::f32 ang = static_cast<Engine::f32>(pillarIdx - 1) * (kTwoPi / static_cast<Engine::f32>(pCount - 1)) + 0.4f;
                    pillarBase = { std::cos(ang) * desc.PillarOrbitRadius, 0.0f, std::sin(ang) * desc.PillarOrbitRadius };
                }
                const Engine::f32 ang = h1 * kTwoPi + t * 5.0f;
                const Engine::f32 rad = 0.25f + 0.95f * h2;
                return {
                    pillarBase.X + std::cos(ang) * rad * desc.ParticleScale,
                    (h3 * 7.5f - 0.8f) * desc.ParticleScale,
                    pillarBase.Z + std::sin(ang) * rad * desc.ParticleScale
                };
            }

            case Engine::Animation::FormationShape::MeteorSphere:
            {
                const Engine::f32 fi = (static_cast<Engine::f32>(localIdx) + 0.5f) / static_cast<Engine::f32>(std::max<Engine::i32>(1, attackPool));
                const Engine::f32 y = 1.0f - 2.0f * fi;
                const Engine::f32 r = std::sqrt(std::max(0.0f, 1.0f - y * y));
                const Engine::f32 th = kGoldenAngleRad * static_cast<Engine::f32>(localIdx) + t * 3.2f;
                const Engine::f32 rad = (2.3f + 0.32f * std::sin(t * 9.0f + fi * 12.0f)) * s;
                return { std::cos(th) * r * rad, y * rad, std::sin(th) * r * rad };
            }

            case Engine::Animation::FormationShape::Hand:
            default:
                if (u < 0.62f)
                {
                    return combine((h1 - 0.5f) * 2.6f, (h2 - 0.5f) * 1.8f, (h3 - 0.5f) * 2.4f);
                }
                else
                {
                    const Engine::i32 finger = localIdx % 5;
                    const Engine::f32 fx = (static_cast<Engine::f32>(finger) - 2.0f) * 0.62f;
                    return combine(fx + (h2 - 0.5f) * 0.28f, -0.5f - h3 * 0.9f, 1.0f + h1 * 1.2f);
                }
            }
        }
    } // namespace

    void FormationBossController::EmitGroundSlamImpactVfx(
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::SceneCamera& camera,
        const System::Math::Vector3& corePos,
        const System::Math::Vector3& groundImpactPos,
        Engine::f32 craterRadius,
        Engine::u32 rayCount,
        const Engine::Serialization::ShakePreset& shake) const
    {
        constexpr Engine::f32 kTwoPi = 2.0f * std::numbers::pi_v<Engine::f32>;
        const auto& cfg = GetConfig();
        const auto& fm = cfg.Formation;

        if (m_fissurePass)
        {
            m_fissurePass->SpawnFissure(groundImpactPos, craterRadius, 2.75f, fm.ImpactRedCore, fm.ImpactRedHot, 2.8f);
            m_fissurePass->SpawnFissure(groundImpactPos, craterRadius * 0.52f, 1.55f, fm.ImpactRedHot, fm.ImpactGoldHot, 3.2f);
        }
        if (m_arcBoltPass)
        {
            m_arcBoltPass->SpawnBolt(
                corePos,
                { groundImpactPos.X, groundImpactPos.Y + 0.25f, groundImpactPos.Z },
                fm.ImpactGoldHot, 0.75f, 0.46f);
            const Engine::u32 rays = std::max<Engine::u32>(1u, rayCount);
            for (Engine::u32 k = 0; k < rays; ++k)
            {
                const Engine::f32 ang = static_cast<Engine::f32>(k) * (kTwoPi / static_cast<Engine::f32>(rays)) + 0.35f;
                const Engine::f32 reach = craterRadius * (0.85f + 0.35f * HashFloat(static_cast<Engine::i32>(k * 17u + rays)));
                const Engine::f32 liftY = (k % 2u == 0u) ? (2.2f + 1.8f * HashFloat(static_cast<Engine::i32>(k * 31u))) : 0.35f;
                const System::Math::Vector3 tipPos{
                    groundImpactPos.X + std::cos(ang) * reach,
                    groundImpactPos.Y + liftY,
                    groundImpactPos.Z + std::sin(ang) * reach
                };
                m_arcBoltPass->SpawnBolt(
                    { groundImpactPos.X, groundImpactPos.Y + 0.25f, groundImpactPos.Z },
                    tipPos, fm.ImpactRedHot, 0.45f, 0.34f);
            }
        }
        ParticlePass.SpawnEffect(
            cfg.VfxEnemyHeavySlam,
            { groundImpactPos.X, groundImpactPos.Y + 0.35f, groundImpactPos.Z },
            { 0.0f, 1.0f, 0.0f },
            std::clamp(craterRadius / 5.2f, 1.0f, 2.2f));
        camera.AddShake(shake.Amplitude, shake.Duration);
    }

    void FormationBossController::SubmitFormationVisuals(
        const Engine::Scene::EntityRecord& enemy,
        EnemyRuntimeState& rtState,
        Engine::f32 dt,
        bool isActivelyAttackingNow)
    {
        if (!m_formationPass)
        {
            return;
        }
        constexpr Engine::f32 kPi = std::numbers::pi_v<Engine::f32>;
        constexpr Engine::f32 kTwoPi = 2.0f * kPi;
        constexpr Engine::f32 kGoldenAngleRad = 2.39996323f;

        const auto& fm = GetConfig().Formation;
        auto& fr = rtState.Formation;
        const System::Math::Vector3 corePos = enemy.Transform.Position;
        const Engine::f32 t = fr.VisualTimer;
        const Engine::f32 shieldRatio = (enemy.Combat.MaxShieldHP > 0.0f)
            ? std::clamp(enemy.Combat.CurrentShieldHP / enemy.Combat.MaxShieldHP, 0.0f, 1.0f)
            : 1.0f;

        const Engine::f32 enrageTarget = enemy.Combat.IsEnraged ? 1.0f : 0.0f;
        fr.EnrageBlend += (enrageTarget - fr.EnrageBlend) * std::min(1.0f, dt * 3.0f);
        fr.HandBlend += ((isActivelyAttackingNow ? 1.0f : 0.0f) - fr.HandBlend) * std::min(1.0f, dt * 10.0f);

        const Engine::f32 windupDur = std::max(0.05f, rtState.CurrentAction.WindupDuration);
        const Engine::f32 recovDur  = std::max(0.10f, rtState.CurrentAction.RecoveryDuration);
        const Engine::f32 windupProgress = (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Windup)
            ? std::clamp(rtState.PhaseTimer / windupDur, 0.0f, 1.0f) : 0.0f;
        bool isJustDodgeFlash = (fr.FlashPulseTimer > 0.0f);
        if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Windup &&
            (windupDur - rtState.PhaseTimer) <= rtState.CurrentAction.FormationAttack.JustDodgeFlashLeadSec)
        {
            isJustDodgeFlash = true;
        }
        Engine::f32 recoveryRemainRatio = 1.0f;
        if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Recovery)
        {
            const Engine::f32 rem = std::max(0.0f, recovDur - rtState.PhaseTimer);
            if (rem < fm.RecoveryEndWarningSec)
            {
                recoveryRemainRatio = std::clamp(rem / std::max(0.05f, fm.RecoveryEndWarningSec), 0.0f, 1.0f);
            }
        }

        // 1. Central Core state colors
        System::Math::Vector3 tgtBot = LerpVec3(fm.CalmCoreBottom, fm.EnragedCoreBottom, fr.EnrageBlend);
        System::Math::Vector3 tgtMid = LerpVec3(fm.CalmCoreMid, fm.EnragedCoreMid, fr.EnrageBlend);
        System::Math::Vector3 tgtTop = LerpVec3(fm.CalmCoreTop, fm.EnragedCoreTop, fr.EnrageBlend);
        Engine::f32 tgtGlow = 1.25f + 0.25f * fr.EnrageBlend;
        Engine::f32 blendSpd = 6.0f;

        if (enemy.Combat.IsShieldBroken)
        {
            const Engine::f32 pulse = 0.5f + 0.5f * std::sin(t * 9.0f);
            tgtBot = { 0.04f, 0.36f, 0.48f };
            tgtMid = fm.ShieldBreakCyanB;
            tgtTop = fm.ImpactGoldHot;
            tgtGlow = 1.75f + 0.55f * pulse;
            blendSpd = 10.0f;
        }
        else if (enemy.Combat.HitFlashTimer > 0.0f)
        {
            tgtBot = { 0.45f, 0.88f, 1.00f };
            tgtMid = { 0.90f, 0.98f, 1.00f };
            tgtTop = { 1.00f, 1.00f, 1.00f };
            tgtGlow = 2.35f;
            blendSpd = 24.0f;
        }
        else if (isJustDodgeFlash)
        {
            tgtBot = fm.ImpactRedHot;
            tgtMid = fm.ImpactGoldHot;
            tgtTop = { 1.00f, 0.98f, 0.78f };
            tgtGlow = 2.40f;
            blendSpd = 24.0f;
        }
        else if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Windup)
        {
            const Engine::f32 charge = std::clamp(0.45f + 0.55f * windupProgress, 0.0f, 1.0f);
            tgtBot = LerpVec3(tgtBot, { 0.45f, 0.02f, 0.04f }, charge);
            tgtMid = LerpVec3(tgtMid, fm.ImpactRedCore, charge);
            tgtTop = LerpVec3(tgtTop, fm.ImpactRedHot, charge);
            tgtGlow = 1.75f + 0.55f * windupProgress;
            blendSpd = 10.0f;
        }
        else if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Active)
        {
            tgtBot = { 0.55f, 0.02f, 0.04f };
            tgtMid = fm.ImpactRedCore;
            tgtTop = fm.ImpactRedHot;
            tgtGlow = 2.25f;
            blendSpd = 18.0f;
        }
        else if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Recovery)
        {
            const Engine::f32 pulse = 0.5f + 0.5f * std::sin(t * 9.0f);
            tgtBot = LerpVec3(tgtBot, { 0.04f, 0.42f, 0.36f }, recoveryRemainRatio);
            tgtMid = LerpVec3(tgtMid, fm.ShieldBreakCyanB, recoveryRemainRatio);
            tgtTop = LerpVec3(tgtTop, fm.ImpactGoldHot, recoveryRemainRatio);
            tgtGlow = 1.65f + 0.45f * pulse * recoveryRemainRatio;
            blendSpd = 10.0f;
        }

        const Engine::f32 lerpA = std::min(1.0f, dt * blendSpd);
        fr.CoreBottomCol = LerpVec3(fr.CoreBottomCol, tgtBot, lerpA);
        fr.CoreMidCol    = LerpVec3(fr.CoreMidCol, tgtMid, lerpA);
        fr.CoreTopCol    = LerpVec3(fr.CoreTopCol, tgtTop, lerpA);
        fr.CoreGlow     += (tgtGlow - fr.CoreGlow) * lerpA;

        Engine::Rendering::FormationCoreSubmission coreSub{};
        coreSub.Position = corePos;
        coreSub.Scale = enemy.EnemyAI.FormationCoreScale;
        coreSub.SpinSpeed = enemy.Combat.IsShieldBroken ? 0.35f :
            ((isActivelyAttackingNow && (rtState.Phase == EnemyAttackPhase::Windup || rtState.Phase == EnemyAttackPhase::Active)) ? 2.1f : 0.95f);
        coreSub.BottomColor = fr.CoreBottomCol;
        coreSub.MidColor = fr.CoreMidCol;
        coreSub.TopColor = fr.CoreTopCol;
        coreSub.GlowIntensity = fr.CoreGlow;
        m_formationPass->SubmitCore(coreSub);

        if (enemy.Combat.IsShieldBroken)
        {
            return;
        }

        // 2. 4-Layer Orbital Cube Swarm + Weapon Morph
        const Engine::i32 totalPts = static_cast<Engine::i32>(std::clamp<Engine::u32>(enemy.EnemyAI.FormationParticleCount, 128u, 1536u));
        const Engine::f32 visualRatio = (shieldRatio > 0.0f) ? (0.35f + 0.65f * shieldRatio) : 0.0f;
        const Engine::i32 activeCount = static_cast<Engine::i32>(static_cast<Engine::f32>(totalPts) * visualRatio);

        const Engine::f32 ambientRatio = isActivelyAttackingNow
            ? std::clamp(enemy.EnemyAI.FormationAttackAmbientRatio, 0.12f, 0.55f)
            : 1.0f;
        const Engine::i32 ambientStride = (isActivelyAttackingNow && ambientRatio > 0.01f)
            ? std::max<Engine::i32>(2, static_cast<Engine::i32>(std::round(1.0f / ambientRatio)))
            : 1;
        Engine::i32 attackPool = 0;
        if (isActivelyAttackingNow)
        {
            for (Engine::i32 i = 0; i < activeCount; ++i)
            {
                if ((i % ambientStride) != 0) ++attackPool;
            }
        }

        Engine::f32 targetOrbitSpeed = 1.0f + 0.40f * fr.EnrageBlend;
        if (isActivelyAttackingNow && (rtState.Phase == EnemyAttackPhase::Windup || rtState.Phase == EnemyAttackPhase::Active))
            targetOrbitSpeed *= 1.55f;
        else if (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Recovery)
            targetOrbitSpeed *= 0.65f;
        fr.OrbitSpeedCur += (targetOrbitSpeed - fr.OrbitSpeedCur) * std::min(1.0f, dt * 5.0f);
        fr.OrbitPhase += dt * fr.OrbitSpeedCur;
        const Engine::f32 ot = fr.OrbitPhase;
        const Engine::f32 orbitScale = 1.0f + 0.14f * fr.EnrageBlend;

        const Engine::f32 flashDur = std::max(0.05f, fm.FlashPulseDurationSec);
        const Engine::f32 flashScalePulse = (fr.FlashPulseTimer > 0.0f)
            ? (0.82f + 0.30f * (1.0f - fr.FlashPulseTimer / flashDur)) : 1.0f;
        const Engine::f32 recoveryScalePulse = (isActivelyAttackingNow && rtState.Phase == EnemyAttackPhase::Recovery)
            ? (1.0f + 0.14f * std::sin(t * 7.5f)) : 1.0f;
        const Engine::f32 handScale = (0.88f + 0.30f * shieldRatio) * flashScalePulse * recoveryScalePulse;

        fr.OrbitPoints.clear();
        fr.WeaponPoints.clear();
        fr.OrbitPoints.reserve(static_cast<std::size_t>(activeCount));
        fr.WeaponPoints.reserve(static_cast<std::size_t>(attackPool));

        const Engine::i32 shellEnd = std::max<Engine::i32>(1, fm.CubeLayerShellEnd);
        const Engine::i32 ringsEnd = std::max<Engine::i32>(shellEnd + 3, fm.CubeLayerRingsEnd);
        const Engine::i32 ribbonsEnd = std::max<Engine::i32>(ringsEnd + 2, fm.CubeLayerRibbonsEnd);
        const Engine::i32 perRing = std::max<Engine::i32>(1, (ringsEnd - shellEnd) / 3);
        const Engine::i32 ribbonSegs = std::max<Engine::i32>(1, (ribbonsEnd - ringsEnd) / 2);

        Engine::i32 attackLocalIdx = 0;
        for (Engine::i32 i = 0; i < activeCount; ++i)
        {
            System::Math::Vector3 idlePt{ 0.0f, 0.0f, 0.0f };
            if (i < shellEnd)
            {
                const Engine::f32 fi = (static_cast<Engine::f32>(i) + 0.5f) / static_cast<Engine::f32>(shellEnd);
                const Engine::f32 y = 1.0f - 2.0f * fi;
                const Engine::f32 r = std::sqrt(std::max(0.0f, 1.0f - y * y));
                const Engine::f32 dir = (i % 2 == 0) ? 1.0f : -1.0f;
                const Engine::f32 th = kGoldenAngleRad * static_cast<Engine::f32>(i) + ot * (1.45f * dir);
                const Engine::f32 rad = enemy.EnemyAI.FormationShellRadius * orbitScale * (1.0f + 0.10f * std::sin(ot * 3.2f + fi * 6.0f));
                idlePt = { std::cos(th) * r * rad, y * rad, std::sin(th) * r * rad };
            }
            else if (i < ringsEnd)
            {
                const Engine::i32 idx = i - shellEnd;
                const Engine::i32 ringId = std::min(2, idx / perRing);
                const Engine::i32 local = idx % perRing;
                const Engine::f32 u = static_cast<Engine::f32>(local) / static_cast<Engine::f32>(perRing);
                const Engine::f32 baseRad = (ringId == 0) ? enemy.EnemyAI.FormationRing1Radius
                    : ((ringId == 1) ? enemy.EnemyAI.FormationRing2Radius : enemy.EnemyAI.FormationRing3Radius);
                const Engine::f32 spinRate = (ringId == 0) ? 1.65f : ((ringId == 1) ? -1.35f : 1.05f);
                const Engine::f32 a = u * kTwoPi + ot * spinRate;
                const Engine::f32 waveR = baseRad * orbitScale * (1.0f + 0.08f * std::sin(a * 4.0f - ot * 2.5f));
                const Engine::f32 x = std::cos(a) * waveR;
                const Engine::f32 y = std::sin(a * 3.0f + ot * 2.0f) * 0.22f * orbitScale;
                const Engine::f32 z = std::sin(a) * waveR;
                const Engine::f32 tiltX = (ringId == 0 ? 0.65f : (ringId == 1 ? -0.95f : 1.15f)) + std::sin(ot * (0.55f + 0.18f * static_cast<Engine::f32>(ringId))) * 0.45f;
                const Engine::f32 tiltZ = (ringId == 0 ? -0.42f : (ringId == 1 ? 0.72f : -0.85f)) + std::cos(ot * (0.48f + 0.15f * static_cast<Engine::f32>(ringId))) * 0.45f;
                const Engine::f32 cy = y * std::cos(tiltX) - z * std::sin(tiltX);
                const Engine::f32 cz = y * std::sin(tiltX) + z * std::cos(tiltX);
                const Engine::f32 rx = x * std::cos(tiltZ) - cy * std::sin(tiltZ);
                const Engine::f32 ry = x * std::sin(tiltZ) + cy * std::cos(tiltZ);
                idlePt = { rx, ry, cz };
            }
            else if (i < ribbonsEnd)
            {
                const Engine::i32 idx = i - ringsEnd;
                const Engine::i32 strand = idx % 2;
                const Engine::i32 seg = idx / 2;
                const Engine::f32 u = static_cast<Engine::f32>(seg) / static_cast<Engine::f32>(ribbonSegs);
                const Engine::f32 theta = u * kTwoPi * 2.25f + ot * 1.85f + static_cast<Engine::f32>(strand) * kPi;
                const Engine::f32 envelope = std::sin(u * kPi);
                const Engine::f32 rad = (1.35f + (enemy.EnemyAI.FormationRibbonMaxRadius - 1.35f) * envelope) * orbitScale;
                const Engine::f32 y = (u * 2.0f - 1.0f) * enemy.EnemyAI.FormationRibbonHeight * orbitScale +
                    std::sin(u * kTwoPi * 2.0f - ot * 2.6f) * 0.45f * orbitScale;
                idlePt = { std::cos(theta) * rad, y, std::sin(theta) * rad };
            }
            else
            {
                const Engine::i32 idx = i - ribbonsEnd;
                const Engine::i32 totalSat = std::max<Engine::i32>(1, totalPts - ribbonsEnd);
                const Engine::i32 satId = idx % 4;
                const Engine::i32 tailIdx = idx / 4;
                const Engine::i32 tailLen = std::max<Engine::i32>(1, totalSat / 4);
                const Engine::f32 tailLag = (static_cast<Engine::f32>(tailIdx) / static_cast<Engine::f32>(tailLen)) * 0.62f;
                const Engine::f32 satT = ot * 1.45f - tailLag + static_cast<Engine::f32>(satId) * (kPi * 0.5f);
                const Engine::f32 satR = enemy.EnemyAI.FormationSatelliteRadius * orbitScale * (0.82f + 0.18f * std::cos(satT * 2.0f));
                const Engine::f32 sx = std::cos(satT) * satR;
                const Engine::f32 sz = std::sin(satT * 1.5f + static_cast<Engine::f32>(satId) * 0.7f) * satR;
                const Engine::f32 sy = std::sin(satT * 2.0f + static_cast<Engine::f32>(satId) * 1.1f) * enemy.EnemyAI.FormationSatelliteHeight * orbitScale;
                const Engine::f32 spread = (0.14f + 0.32f * (static_cast<Engine::f32>(tailIdx) / static_cast<Engine::f32>(tailLen))) * orbitScale;
                idlePt = {
                    sx + (HashFloat(i * 3 + 1) - 0.5f) * spread,
                    sy + (HashFloat(i * 3 + 2) - 0.5f) * spread,
                    sz + (HashFloat(i * 3 + 3) - 0.5f) * spread
                };
            }

            const bool keepOrbiting = !isActivelyAttackingNow || ((i % ambientStride) == 0);
            if (fr.HandBlend > 0.01f && !keepOrbiting && attackPool > 0)
            {
                const Engine::i32 li = attackLocalIdx++;
                const System::Math::Vector3 off = ComputeFormationShapeOffset(
                    rtState.CurrentAction.FormationAttack,
                    li, attackPool, handScale, t,
                    fr.AttackRightDir, fr.AttackForwardDir,
                    fr.HandWorldPos, fr.HandSecondaryPos);
                const System::Math::Vector3 targetRel{
                    (fr.HandWorldPos.X - corePos.X) + off.X,
                    (fr.HandWorldPos.Y - corePos.Y) + off.Y,
                    (fr.HandWorldPos.Z - corePos.Z) + off.Z
                };
                fr.WeaponPoints.push_back(LerpVec3(idlePt, targetRel, fr.HandBlend));
            }
            else
            {
                fr.OrbitPoints.push_back(idlePt);
            }
        }

        const Engine::f32 cubeBaseSize = fm.CubeBaseSize * (1.0f + (1.0f - shieldRatio) * 0.22f);
        const System::Math::Vector3 blueA = LerpVec3({ 0.03f, 0.24f, 0.88f }, { 0.14f, 0.16f, 0.96f }, fr.EnrageBlend);
        const System::Math::Vector3 blueB = LerpVec3({ 0.14f, 0.82f, 1.00f }, { 0.36f, 0.72f, 1.00f }, fr.EnrageBlend);
        const System::Math::Vector3 blueC{ 0.78f, 0.96f, 1.00f };

        if (!fr.OrbitPoints.empty())
        {
            Engine::Rendering::FormationCubeBatchSubmission orbitBatch{};
            orbitBatch.Origin = corePos;
            orbitBatch.RelativePoints = fr.OrbitPoints;
            orbitBatch.ColorA = blueA;
            orbitBatch.ColorB = blueB;
            orbitBatch.ColorC = blueC;
            orbitBatch.CubeSize = cubeBaseSize * 0.92f;
            orbitBatch.GlowIntensity = (enemy.Combat.HitFlashTimer > 0.0f) ? 2.1f : 1.45f;
            m_formationPass->SubmitCubeBatch(orbitBatch);
        }

        if (!fr.WeaponPoints.empty())
        {
            Engine::Rendering::FormationCubeBatchSubmission wepBatch{};
            wepBatch.Origin = corePos;
            wepBatch.RelativePoints = fr.WeaponPoints;
            wepBatch.ColorA = fm.ImpactRedCore;
            wepBatch.ColorB = fm.ImpactRedHot;
            wepBatch.ColorC = fm.ImpactGoldHot;
            wepBatch.CubeSize = cubeBaseSize * 1.15f;
            wepBatch.GlowIntensity = 1.85f;

            if (enemy.Combat.HitFlashTimer > 0.0f)
            {
                wepBatch.ColorA = { 0.45f, 0.92f, 1.00f };
                wepBatch.ColorB = { 1.00f, 1.00f, 1.00f };
                wepBatch.ColorC = { 1.00f, 1.00f, 1.00f };
                wepBatch.GlowIntensity = 2.35f;
            }
            else if (isJustDodgeFlash)
            {
                wepBatch.ColorA = { 1.00f, 0.68f, 0.06f };
                wepBatch.ColorB = fm.ImpactGoldHot;
                wepBatch.ColorC = { 1.00f, 1.00f, 0.92f };
                wepBatch.CubeSize *= 1.12f;
                wepBatch.GlowIntensity = 2.35f;
            }
            else if (rtState.Phase == EnemyAttackPhase::Windup)
            {
                const Engine::f32 rT = std::clamp(0.55f + 0.45f * windupProgress, 0.0f, 1.0f);
                wepBatch.ColorA = LerpVec3(blueA, fm.ImpactRedCore, rT);
                wepBatch.ColorB = LerpVec3(blueB, fm.ImpactRedHot, rT);
                wepBatch.ColorC = fm.ImpactGoldHot;
                wepBatch.CubeSize *= (1.0f + 0.22f * windupProgress);
                wepBatch.GlowIntensity = 1.55f + 0.55f * windupProgress;
            }
            else if (rtState.Phase == EnemyAttackPhase::Active)
            {
                wepBatch.ColorA = fm.ImpactRedCore;
                wepBatch.ColorB = fm.ImpactRedHot;
                wepBatch.ColorC = fm.ImpactGoldHot;
                wepBatch.CubeSize *= 1.24f;
                wepBatch.GlowIntensity = 2.15f;
            }
            else if (rtState.Phase == EnemyAttackPhase::Recovery)
            {
                const Engine::f32 recPulse = 0.5f + 0.5f * std::sin(t * 9.5f);
                wepBatch.ColorA = LerpVec3(blueA, fm.ShieldBreakCyanB, recoveryRemainRatio);
                wepBatch.ColorB = LerpVec3(blueB, fm.ImpactGoldHot, recoveryRemainRatio);
                wepBatch.ColorC = { 1.00f, 0.98f, 0.78f };
                wepBatch.GlowIntensity = 1.60f + 0.55f * recPulse * recoveryRemainRatio;
            }
            m_formationPass->SubmitCubeBatch(wepBatch);
        }
    }
} // namespace Game