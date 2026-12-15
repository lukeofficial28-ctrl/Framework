#pragma once

#include "Engine/Data/Config/CombatConfigData.h"
#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::Serialization
{
    struct EngineRuntimeConfig
    {
        std::string InitialStageManifest = "Assets/Data/Stages/Stage1/Stage1.stage.json";
        std::string DefaultScenePath = "Assets/Data/Scenes/DefaultScene.json";
        std::string PlayerEntityName = "PlayerCharacter";
    };

    struct PlayerConfig
    {
        // ULT
        f32 UltInitialPoints = 0.35f;
        f32 UltPassiveRegenPerSec = 0.04f;
        f32 UltGainOnJustDodge = 0.28f;
        f32 UltGainOnHit = 0.06f;
        std::array<f32, 4> ComboUltGainScales{{ 0.85f, 1.0f, 1.3f, 2.0f }};
        f32 UltChargeDurationSec = 0.65f;
        f32 UltDashDurationSec = 0.20f;
        f32 UltDashDistance = 10.5f;
        f32 UltTotalDurationSec = 1.85f;
        f32 UltInvincibleSec = 2.0f;
        f32 UltMultiHitIntervalSec = 0.055f;
        f32 UltMultiHitRadius = 4.8f;
        f32 UltMultiHitHeight = 3.0f;
        f32 UltMultiHitDamage = 28.0f;
        f32 UltMultiHitKnockback = 3.0f;
        f32 UltMultiHitStopSec = 0.03f;
        f32 UltFinisherRadius = 6.5f;
        f32 UltFinisherHeight = 3.5f;
        f32 UltFinisherDamage = 95.0f;
        f32 UltFinisherKnockback = 14.0f;
        f32 UltFinisherHitStopSec = 0.14f;
        ShakePreset UltFinisherShake{ 0.36f, 0.28f };
        f32 UltGhostCaptureIntervalSec = 0.045f;
        System::Math::Vector3 UltGhostColor{ 1.0f, 0.78f, 0.18f };
        f32 UltGhostDurationSec = 0.44f;
        System::Math::Vector3 UltBoltPrimaryColor{ 1.0f, 0.80f, 0.20f };
        System::Math::Vector3 UltBoltSecondaryColor{ 0.25f, 0.90f, 1.0f };
        System::Math::Vector4 UltTrailColor{ 1.0f, 0.76f, 0.16f, 0.96f };
        f32 UltTrailEmissive = 2.6f;
        f32 UltTrailWidth = 1.35f;
        f32 UltTrailLifetimeSec = 0.28f;
        i32 UltFinisherBoltCount = 6;
        f32 UltFinisherBoltRadius = 4.2f;
        std::string UltVfxHitPath = "Assets/VFX/Hit_PlayerUltLightning.json";

        // Just Dodge
        f32 JustDodgeSlowDurationSec = 0.35f;
        f32 JustDodgeSlowTimeScale = 0.24f;
        f32 JustDodgeCounterWindowSec = 1.15f;
        f32 JustDodgeInvincibleSec = 0.55f;
        ShakePreset JustDodgeShake{ 0.24f, 0.20f };
        std::string VfxJustDodgeFlash = "Assets/VFX/Hit_JustDodgeFlash.json";
        std::string VfxDodgeDust = "Assets/VFX/DodgeDust.json";

        // Flash Counter
        f32 FlashCounterMaxRange = 10.5f;
        f32 FlashCounterWeakPointMaxRange = 28.0f;
        f32 FlashCounterSearchRange = 10.0f;
        f32 FlashCounterStopDistance = 1.45f;
        f32 FlashCounterInvincibleSec = 0.48f;
        f32 FlashCounterDamageMultiplier = 1.50f;
        f32 FlashCounterAnimSpeedMultiplier = 1.32f;
        f32 FlashCounterStepMultiplier = 1.25f;
        System::Math::Vector3 FlashCounterGhostColor{ 0.18f, 0.90f, 1.0f };
        f32 FlashCounterGhostDurationSec = 0.42f;
        System::Math::Vector3 FlashCounterBoltColor{ 0.20f, 0.92f, 1.0f };
        f32 FlashCounterBoltHalfWidth = 0.42f;
        f32 FlashCounterBoltLifetimeSec = 0.30f;
        System::Math::Vector4 FlashCounterTrailColor{ 0.16f, 0.88f, 1.0f, 0.96f };

        // Input buffers & combat cancels
        f32 InputBufferDodgeSec = 0.18f;
        f32 InputBufferAttackSec = 0.20f;
        f32 InputBufferJumpSec = 0.16f;
        f32 InputBufferUltSec = 0.20f;
        f32 HitReactEvadeCancelSec = 0.18f;
        f32 HitReactActionCancelSec = 0.36f;
        f32 DashAttackDamageMultiplier = 1.25f;
        f32 DashAttackStepMultiplier = 1.35f;

        // Dodge & Movement
        i32 DodgeMaxCharges = 2;
        f32 DodgeChargeRegenSec = 0.60f;
        f32 DodgeChainGateSec = 0.16f;
        f32 DodgeMinInvincibleSec = 0.36f;
        f32 DodgeInvinciblePadSec = 0.14f;
        f32 DodgeJustWindowSec = 0.16f;
        f32 DodgeLateCancelSec = 0.05f;
        f32 DodgeSpeedCurveStart = 1.32f;
        f32 DodgeSpeedCurveDrop = 0.72f;
        f32 DodgeGhostIntervalSec = 0.055f;
        f32 DodgeGhostDurationSec = 0.32f;
        System::Math::Vector3 DodgeGhostColorNormal{ 0.14f, 0.62f, 1.00f };
        System::Math::Vector3 DodgeGhostColorCounter{ 0.16f, 0.95f, 1.00f };
        f32 AirDashGravityScale = 0.22f;
        f32 AirMoveSpeedMultiplier = 0.72f;
        f32 TurnSpeedMove = 22.0f;
        f32 SoftLockOnRange = 6.5f;
        f32 DashCancelMinFrame = 12.0f;
        f32 DodgeCooldownSec = 0.38f;
        f32 DashAttackMinElapsedSec = 0.08f;
        f32 JumpInitialVelocity = 8.4f;
        f32 JumpGravity = 22.0f;
        std::string JumpClipName = "Jump";
        f32 PlungeCooldownSec = 3.5f;
        f32 PlungeMinAirTimeSec = 0.14f;
        f32 PlungeDamage = 24.0f;
        f32 PlungeRadius = 2.85f;
        f32 PlungeKnockback = 7.5f;
        f32 LockOnMaxRange = 30.0f;
        f32 StandoffPadding = 0.15f;
        f32 StandoffPushScale = 0.65f;
        f32 StandoffMaxPush = 0.28f;
        f32 RmbTapMaxSec = 0.20f;
        f32 RmbTapMaxDragPx = 12.0f;

        // StandUp Intro
        std::string StandUpIntroClipName = "SpecialSkill";
        f32 StandUpIntroClipStartSec = 0.15f;
        f32 StandUpIntroSkipMinSec = 0.35f;
        f32 StandUpIntroHoldSec = 0.65f;
        f32 StandUpIntroTransitionSec = 1.00f;
    };

    struct CameraConfig
    {
        // TPS
        f32 BaseFovDeg = 60.0f;
        f32 TargetDistance = 4.8f;
        f32 PivotHeight = 1.35f;
        f32 ShoulderOffset = 0.65f;
        f32 DefaultPitchRad = 0.24f;
        f32 SensitivityX = 0.0055f;
        f32 SensitivityY = 0.0045f;
        f32 HorizontalFollowSpeed = 14.0f;
        f32 VerticalFollowSpeed = 6.5f;
        f32 DashFovAdd = 8.0f;
        f32 DashDistanceAdd = 0.42f;

        // Lock-On
        f32 LockOnFocusPullRatio = 0.46f;
        f32 LockOnFocusPullMax = 3.8f;
        f32 LockOnDistanceAdd = 1.45f;
        f32 LockOnShoulderAdd = 1.10f;
        f32 LockOnPivotLiftY = 0.36f;
        f32 LockOnBasePitchRad = 0.42f;
        f32 LockOnBlendSpeed = 6.5f;

        // Collision
        f32 CollisionSmoothIn = 0.045f;
        f32 CollisionSmoothOut = 0.28f;
        f32 CollisionLiftAmount = 0.42f;
        f32 WallMargin = 0.32f;
        f32 MinArmLength = 0.65f;
        f32 GroundFloorOffset = -1.05f;

        // ULT cinematic
        f32 CinematicTelephotoFovDeg = 46.0f;
        f32 UltBlendOutDurationSec = 0.42f;
        f32 UltPhaseInEndSec = 0.12f;
        f32 UltPhasePassEndSec = 0.55f;
        f32 UltPhasePanEndSec = 0.92f;
        f32 UltPassForwardDist = 10.2f;
        f32 UltPassLeftOffset = 3.8f;
        f32 UltPassEyeHeight = 0.70f;
        f32 UltPassFocusForwardDist = 6.5f;
        f32 UltPassFocusHeight = 0.95f;
        f32 UltFinishForwardDist = 12.8f;
        f32 UltFinishLeftOffset = 2.6f;
        f32 UltFinishEyeHeight = 0.90f;
        f32 UltFinishFocusForwardDist = 10.8f;
        f32 UltFinishFocusHeight = 1.20f;

        // Intro cinematic
        f32 IntroHeroFovDeg = 50.0f;
        f32 IntroFrontDistStart = 3.65f;
        f32 IntroFrontDistEnd = 3.10f;
        f32 IntroSideOffsetStart = 1.22f;
        f32 IntroSideOffsetEnd = 1.02f;
        f32 IntroCamHeightStart = 2.55f;
        f32 IntroCamHeightEnd = 2.28f;
        f32 IntroFocusHeightStart = 1.16f;
        f32 IntroFocusHeightEnd = 1.40f;

        // Orbits
        f32 ClearOrbitDistance = 16.5f;
        f32 ClearOrbitPitchDeg = 14.0f;
        f32 ClearOrbitSpeedDeg = 18.0f;
        f32 TitleOrbitRadius = 13.8f;
        f32 TitleOrbitHeight = 6.0f;
        f32 TitleOrbitSpeed = 0.24f;
        System::Math::Vector3 TitleOrbitLookAt{ 0.0f, 1.6f, 0.5f };
    };

    struct GameFlowConfig
    {
        // Flow
        f32 TitleWarpDurationSec = 0.68f;
        f32 TitleWarpPreloadHoldRatio = 0.55f;
        f32 SceneFadeInSpeed = 2.2f;
        f32 EndSlowMotionScale = 0.22f;
        f32 TitleBarRefreshSec = 0.25f;

        // Result choreography
        f32 BannerDelaySec = 0.16f;
        f32 BannerDurationSec = 0.65f;
        f32 SlideUpDelaySec = 1.15f;
        f32 SlideUpDurationSec = 0.55f;
        f32 ClearCountStartSec = 1.40f;
        f32 ClearCountDurationSec = 0.68f;
        f32 DeathCountStartSec = 1.05f;
        f32 DeathCountDurationSec = 0.60f;
        f32 RankStampDelaySec = 2.08f;
        f32 RankStampDurationSec = 0.48f;
        f32 ClearMenuDelaySec = 2.35f;
        f32 DeathMenuDelaySec = 1.65f;
        f32 TickIntervalSec = 0.072f;

        // Scoring
        f32 TimeTierSSec = 95.0f;
        f32 TimeTierASec = 135.0f;
        f32 TimeTierBSec = 190.0f;
        i32 TimeScoreS = 50;
        i32 TimeScoreA = 38;
        i32 TimeScoreB = 25;
        i32 TimeScoreC = 12;
        i32 JustDodgePointsEach = 7;
        i32 JustDodgeMaxPoints = 25;
        i32 HitsZeroBonus = 25;
        i32 HitsOneBonus = 8;
        i32 HitsThreePenalty = -5;
        i32 HitsSixPenalty = -18;
        i32 HitsManyPenalty = -30;
        i32 PoiseBreakPointsEach = 4;
        i32 PoiseBreakMaxPoints = 12;
        i32 CounterPointsEach = 3;
        i32 CounterMaxPoints = 12;
        i32 MaxComboThreshold = 15;
        i32 MaxComboBonus = 8;
        i32 RankSMinScore = 88;
        bool RankSRequireZeroHits = true;
        i32 RankAMinScore = 65;
        i32 RankBMinScore = 42;
    };

    struct TitleThemePalette
    {
        System::Math::Vector3 Primary{ 1.00f, 0.58f, 0.16f };
        System::Math::Vector3 Secondary{ 0.88f, 0.18f, 0.24f };
        System::Math::Vector3 Core{ 1.00f, 0.92f, 0.72f };
    };

    struct RankGradientPalette
    {
        System::Math::Vector3 Core{ 0.12f, 0.30f, 0.92f };
        System::Math::Vector3 Mid{ 0.36f, 0.78f, 1.00f };
        System::Math::Vector3 Outer{ 0.84f, 0.94f, 1.00f };
    };

    struct VisualThemeConfig
    {
        // TitleCore
        f32 TitleCoreCenterXNorm = 0.685f;
        f32 TitleIntroDurationSec = 0.85f;
        f32 TitleColorBlendSpeed = 6.5f;
        f32 TitleSettingsBlendSpeed = 10.0f;
        std::array<TitleThemePalette, 3> TitleThemes{{
            { { 1.00f, 0.58f, 0.16f }, { 0.88f, 0.18f, 0.24f }, { 1.00f, 0.92f, 0.72f } },
            { { 0.96f, 0.22f, 0.44f }, { 0.56f, 0.16f, 0.88f }, { 1.00f, 0.84f, 0.92f } },
            { { 0.18f, 0.78f, 1.00f }, { 0.10f, 0.36f, 0.82f }, { 0.84f, 0.96f, 1.00f } }
        }};

        // PostProcess
        f32 DefaultBloomThreshold = 1.25f;
        f32 DefaultBloomSoftKnee = 0.25f;
        f32 DefaultBloomIntensity = 0.45f;
        f32 DefaultExposure = 1.05f;
        f32 DesaturationRampSec = 0.95f;
        f32 ClearMaxDesaturation = 0.88f;
        f32 DeathMaxDesaturation = 0.94f;
        f32 ClearPreserveEnergy = 1.0f;
        f32 DeathPreserveEnergy = 0.45f;
        f32 ClearVignetteAdd = 0.34f;
        f32 DeathVignetteAdd = 0.52f;
        System::Math::Vector3 DeathVignetteColor{ 0.60f, 0.04f, 0.08f };
        f32 ClearInitialChromaticSpike = 0.055f;
        f32 DeathInitialChromaticSpike = 0.065f;
        f32 DeathChromaticBase = 0.008f;
        f32 ChromaticDecaySpeed = 0.12f;
        f32 ClearInitialFlash = 0.50f;
        f32 DeathInitialFlash = 0.35f;
        f32 FlashDecaySpeed = 1.8f;
        f32 RankStampChromaticSpike = 0.042f;
        f32 RankStampFlashAmount = 0.38f;

        // VoxelVortex (index 0=C, 1=B, 2=A, 3=S)
        u32 VortexCubeCount = 768;
        f32 VortexBaseRadius = 3.05f;
        f32 VortexCubeSize = 0.155f;
        f32 VortexSpinSpeed = 0.62f;
        f32 VortexGlowIntensity = 1.90f;
        f32 VortexExpandDurationSec = 1.05f;
        f32 VortexFadeInDurationSec = 0.35f;
        f32 VortexCenterYOffset = 2.85f;
        std::array<RankGradientPalette, 4> RankGradients{{
            { { 0.12f, 0.30f, 0.92f }, { 0.36f, 0.78f, 1.00f }, { 0.84f, 0.94f, 1.00f } }, // C
            { { 0.24f, 0.04f, 1.00f }, { 0.78f, 0.12f, 1.00f }, { 1.00f, 0.36f, 0.84f } }, // B
            { { 0.04f, 0.14f, 1.00f }, { 0.00f, 0.88f, 1.00f }, { 0.32f, 1.00f, 0.84f } }, // A
            { { 1.00f, 0.22f, 0.02f }, { 1.00f, 0.80f, 0.05f }, { 1.00f, 0.98f, 0.50f } }  // S
        }};

        // Grid
        f32 GridMinorStep = 1.0f;
        f32 GridMajorStep = 10.0f;
        f32 GridFadeDistance = 80.0f;
    };

    struct AudioCueDef
    {
        std::string SoundKey;
        f32 Volume = 1.0f;
        f32 Pitch = 1.0f;
        f32 PitchJitter = 0.0f;
        f32 CooldownSec = 0.0f;
    };

    struct AudioConfig
    {
        std::unordered_map<std::string, std::string> Aliases;
        std::unordered_map<std::string, AudioCueDef> Cues;
    };

    struct InputConfig
    {
        std::unordered_map<std::string, std::vector<std::string>> ActionBindings;
    };
} // namespace Engine::Serialization
