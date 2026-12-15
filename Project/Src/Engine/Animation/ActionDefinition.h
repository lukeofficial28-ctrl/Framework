#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/CoreTypes.h"

#include <string>
#include <vector>

namespace Engine::Animation
{
    enum class FormationShape : u8
    {
        Hand = 0,
        SweepPalm,
        TwinHands,
        DrillFist,
        GreatSword,
        TripleClaw,
        MultiPillar,
        MeteorSphere
    };

    enum class FormationTrajectory : u8
    {
        OverheadSlam = 0,
        HorizontalSweep,
        TwinClap,
        LinearRush,
        VerticalSlash,
        MultiStrike,
        MultiPillar,
        MeteorDrop
    };

    // Optional generic particle-formation attack trajectory descriptor (reusable by ANY boss/enemy JSON)
    struct FormationAttackDesc
    {
        bool Enabled = false;
        FormationShape Shape = FormationShape::Hand;
        FormationTrajectory Trajectory = FormationTrajectory::OverheadSlam;
        f32 ActiveDurationSec = 0.45f;
        f32 WindupStartHeight = 3.4f;
        f32 WindupPeakHeight = 8.4f;
        f32 ActiveEndHeight = 0.95f;
        f32 SweepSpan = 0.0f;
        f32 RushOvershoot = 0.0f;
        u32 MultiHitCount = 1u;
        u32 PillarCount = 1u;
        f32 PillarOrbitRadius = 0.0f;
        f32 WindupEasePower = 2.2f;
        f32 ActiveEasePower = 3.0f;
        f32 ParticleScale = 1.32f;
        f32 RecoveryRestForward = 0.0f;
        f32 RecoveryRestRight = 0.0f;
        f32 HitRadius = 2.65f;
        f32 HitWindowStart = 0.05f;
        f32 HitWindowEnd = 0.35f;
        f32 Damage = 20.0f;
        f32 KnockbackForce = 6.0f;
        f32 HitStopSec = 0.08f;
        f32 JustDodgeFlashLeadSec = 0.34f;
        f32 ImpactCraterRadius = 7.2f;
        u32 ImpactLightningRays = 6u;
        u32 ImpactFissureLineCount = 1u;
        bool SkyLightningOnImpact = false;
    };

    struct ActionAsset
    {
        std::string Id;
        std::string DisplayName;
        std::string ClipName;
        f32 PlaybackSpeed = 1.0f;

        // Optional 3-phase attack clips (Omen -> Active -> Rear_Gap)
        std::string WindupClipName;
        f32 WindupDuration = 0.0f;
        f32 WindupAnimSpeed = 1.0f;
        f32 WindupTrackingLockSec = 0.26f;
        std::string RecoveryClipName;
        f32 RecoveryDuration = 0.0f;
        f32 RecoveryAnimSpeed = 1.0f;
        bool RecoveryCanCancelByHit = true;

        // Data-driven AI attack selection metadata (zero per-enemy scripts)
        f32 MinRange = 0.0f;
        f32 MaxRange = 4.5f;
        f32 Weight = 1.0f;
        f32 Cooldown = 2.0f;
        bool SuperArmor = false;
        bool EnragedOnly = false;

        FormationAttackDesc FormationAttack{};
        ActionPhaseTimeline Phases{};
        AnimationClipTimeline Timeline{};
    };

    using ActionDefinition = ActionAsset;
    using NotifyEventType = NotifyTrackType;
    using TimelineEvent = AnimationNotifyEvent;

    struct CharacterActionSet
    {
        std::string CharacterId;
        std::string DisplayName;
        std::string ModelAssetPath;
        std::vector<ActionAsset> Actions;
    };
} // namespace Engine::Animation
