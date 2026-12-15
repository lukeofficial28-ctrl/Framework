#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <string>
#include <vector>

namespace Engine::Serialization
{
    struct ShakePreset
    {
        f32 Amplitude = 0.18f;
        f32 Duration = 0.14f;
    };

    struct CombatPhysicsConfig
    {
        f32 DefaultLightKnockback = 5.5f;
        f32 DefaultHeavyKnockback = 8.5f;
        f32 KnockbackDamping = 9.0f;
        f32 HitStopTimeScale = 0.05f;
        f32 DeathFallAngleDeg = -82.0f;
        f32 DeathFallBlendSpeed = 8.0f;
        f32 ObbHurtBoxPadding = 0.25f;
    };

    struct CombatAudioCueNames
    {
        std::string HitLight = "HitLight";
        std::string HitHeavy = "HitHeavy";
        std::string CounterHit = "CounterHit";
        std::string PlayerHit = "PlayerHit";
        std::string PlayerHitHeavy = "PlayerHitHeavy";
        std::string PoiseBreak = "PoiseBreak";
        std::string Evade = "Evade";
        std::string EnemyDefeat = "EnemyDefeat";
        std::string ShieldBreak = "BarrierUnlock";
        std::string BossHeavyImpact = "UltFinish";
        std::string JustDodgeWarningSE = "ui_hover";
    };

    struct CombatCalloutStrings
    {
        std::string Evade = "EVADE!";
        std::string Counter = "COUNTER!";
        std::string PoiseBreak = "POISE BREAK!";
        std::string ShieldBreak = "SHIELD BREAK!";
        std::string CoreExposed = "CORE EXPOSED!";
        std::string Enraged = "ENRAGED!";
    };

    struct FormationBossConfig
    {
        f32 RecoveryEndWarningSec = 0.80f;
        f32 FallenFloorOffset = 0.85f;
        f32 FallenGravity = 24.0f;
        f32 FallenBounceDamping = 0.32f;
        f32 FallenBounceThreshold = 3.5f;
        f32 WindupCoreLead = 4.2f;
        f32 WindupMaxVisibleHeight = 6.2f;
        f32 WindupMaxLateral = 6.5f;
        f32 MinAttackRange = 30.0f;
        f32 ShieldRecoveryCooldownSec = 1.10f;
        f32 FlashPulseDurationSec = 0.22f;
        f32 CubeBaseSize = 0.26f;
        i32 CubeLayerShellEnd = 160;
        i32 CubeLayerRingsEnd = 496;
        i32 CubeLayerRibbonsEnd = 816;

        ShakePreset ShakeShieldBreak{ 0.46f, 0.68f };
        ShakePreset ShakeDeathDisintegration{ 0.60f, 0.82f };
        ShakePreset ShakeEnrage{ 0.56f, 0.80f };
        ShakePreset ShakeFallenLand{ 0.32f, 0.48f };
        ShakePreset ShakeMeteorImpact{ 0.56f, 0.72f };
        ShakePreset ShakeMultiPillarImpact{ 0.42f, 0.52f };
        ShakePreset ShakeVerticalSlashImpact{ 0.38f, 0.48f };
        ShakePreset ShakeDefaultSlamImpact{ 0.34f, 0.44f };

        System::Math::Vector3 CalmCoreBottom{ 0.03f, 0.09f, 0.34f };
        System::Math::Vector3 CalmCoreMid{ 0.08f, 0.62f, 0.96f };
        System::Math::Vector3 CalmCoreTop{ 0.58f, 0.92f, 1.00f };
        System::Math::Vector3 EnragedCoreBottom{ 0.14f, 0.06f, 0.42f };
        System::Math::Vector3 EnragedCoreMid{ 0.28f, 0.52f, 1.00f };
        System::Math::Vector3 EnragedCoreTop{ 0.78f, 0.88f, 1.00f };
        System::Math::Vector3 ImpactRedCore{ 1.00f, 0.06f, 0.04f };
        System::Math::Vector3 ImpactRedHot{ 1.00f, 0.48f, 0.12f };
        System::Math::Vector3 ImpactGoldHot{ 1.00f, 0.88f, 0.35f };
        System::Math::Vector3 ShieldBreakCyanA{ 0.08f, 0.72f, 1.00f };
        System::Math::Vector3 ShieldBreakCyanB{ 0.65f, 1.00f, 0.95f };
    };

    struct CombatConfig
    {
        // Damage & multipliers
        f32 CounterMultiplier = 1.30f;
        f32 PoiseBreakMultiplier = 1.45f;
        f32 HeavyHitMultiplierThreshold = 1.80f;
        f32 HeavyExtraMultiplierThreshold = 1.35f;
        f32 HeavyEnemyMultiplierThreshold = 1.60f;
        std::vector<std::string> HeavyEnemyActionSetIds{ "Crab" };

        // Poise
        f32 PoiseBaseDamage = 24.0f;
        f32 PoiseCounterMultiplier = 1.50f;
        f32 PoiseHeavyMultiplier = 1.65f;
        f32 PoiseDirectNormalDamage = 22.0f;
        f32 PoiseDirectCriticalDamage = 48.0f;
        f32 PoiseBreakDurationSec = 3.2f;
        f32 PoiseRecoverDelaySec = 3.5f;
        f32 PoiseRecoverPerSec = 18.0f;

        // Enemy AI & Telegraph
        f32 EnrageHpRatio = 0.50f;
        f32 EnragedCooldownRate = 1.25f;
        f32 MinAttackCooldownSec = 0.60f;
        f32 ActionRangeTolerance = 0.35f;
        f32 RepeatActionWeightPenalty = 0.30f;
        f32 JustDodgeDetectRadius = 6.2f;
        f32 JustDodgeWindupTailSec = 0.45f;
        u32 MaxSimultaneousAttackers = 2;
        f32 InitialAttackCooldownSec = 0.80f;
        f32 TurnSpeedWindup = 9.0f;
        f32 TurnSpeedChase = 7.0f;
        f32 TurnSpeedRoar = 12.0f;
        f32 SeparationPadding = 0.65f;
        f32 SeparationWeight = 0.55f;
        f32 StrafeSpeedRatio = 0.42f;
        f32 ApproachStopRatio = 0.78f;
        f32 StrafeMinDistance = 1.20f;
        f32 NavRepathIntervalSec = 0.20f;
        f32 NavFailRepathIntervalSec = 0.35f;
        f32 NavGoalMoveThresholdSq = 0.56f;
        f32 NavWaypointReachTol = 0.70f;
        f32 NavFinalWaypointReachTol = 0.45f;

        f32 TelegraphHoldThreshold = 0.78f;
        f32 TelegraphMinFreq = 3.5f;
        f32 TelegraphMaxFreq = 16.0f;
        f32 TelegraphMaxIntensity = 9.5f;
        System::Math::Vector3 TelegraphNormalBaseColor{ 1.0f, 0.48f, 0.06f };
        System::Math::Vector3 TelegraphNormalPeakColor{ 1.0f, 0.12f, 0.02f };
        System::Math::Vector3 TelegraphUnblockableBaseColor{ 1.0f, 0.08f, 0.22f };
        System::Math::Vector3 TelegraphUnblockablePeakColor{ 1.0f, 0.00f, 0.25f };
        System::Math::Vector3 PoiseBreakEmissiveTint{ 1.0f, 0.78f, 0.14f };
        System::Math::Vector3 EnrageEmissiveTint{ 1.0f, 0.22f, 0.16f };
        System::Math::Vector3 RoarEmissiveTint{ 1.0f, 0.08f, 0.18f };

        // Feedback
        f32 ComboResetSec = 3.5f;
        f32 PopupLifetimeSec = 0.90f;
        f32 CalloutLifetimeSec = 1.15f;
        f32 PopupRiseSpeed = 1.15f;
        f32 HitFlashDurationSec = 0.14f;
        f32 HitFlashPeakIntensity = 1.45f;
        f32 ShieldHitFlashDurationSec = 0.18f;
        f32 DefaultEmissiveMapIntensity = 2.0f;
        System::Math::Vector3 HitFlashEmissive{ 1.65f, 1.65f, 1.65f };
        f32 MinHitStopSec = 0.04f;
        f32 KillSlowBossSec = 0.34f;
        f32 KillSlowWaveSec = 0.22f;
        f32 KillSlowTimeScale = 0.24f;
        ShakePreset ShakePlayerHit{ 0.28f, 0.20f };
        ShakePreset ShakeEnemyHit{ 0.18f, 0.14f };
        ShakePreset ShakePoiseBreak{ 0.32f, 0.24f };
        ShakePreset ShakeKill{ 0.32f, 0.24f };
        ShakePreset ShakeBossDirectKill{ 0.36f, 0.28f };
        ShakePreset ShakeDirectCrit{ 0.24f, 0.18f };
        ShakePreset ShakeDirectNormal{ 0.14f, 0.10f };

        // Hit VFX JSON paths
        std::string VfxPlayerSwordSlash = "Assets/VFX/Hit_PlayerSwordSlash.json";
        std::string VfxPlayerSwordHeavy = "Assets/VFX/Hit_PlayerSwordHeavy.json";
        std::string VfxPlayerCounterBreak = "Assets/VFX/Hit_PlayerCounterBreak.json";
        std::string VfxPlayerUltLightning = "Assets/VFX/Hit_PlayerUltLightning.json";
        std::string VfxEnemyClaw = "Assets/VFX/Hit_EnemyClaw.json";
        std::string VfxEnemyHeavySlam = "Assets/VFX/Hit_EnemyHeavySlam.json";

        // Sub-configs eliminating all hardcoded magic numbers / strings / palettes
        CombatPhysicsConfig Physics{};
        CombatAudioCueNames AudioCues{};
        CombatCalloutStrings Callouts{};
        FormationBossConfig Formation{};

        [[nodiscard]] bool IsHeavyEnemyActionSet(const std::string& id) const noexcept
        {
            for (const auto& s : HeavyEnemyActionSetIds)
            {
                if (s == id) return true;
            }
            return false;
        }
    };
} // namespace Engine::Serialization
