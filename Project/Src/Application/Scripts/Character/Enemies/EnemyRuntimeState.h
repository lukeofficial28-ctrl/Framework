#pragma once

#include "Engine/Animation/ActionDefinition.h"
#include "Engine/Animation/AnimationNotifySystem.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"

#include <string>
#include <vector>

namespace Game
{
    enum class EnemyAttackPhase : Engine::u8
    {
        None = 0,
        Windup,
        Active,
        Recovery
    };

    struct EnemyNavCache
    {
        std::vector<System::Math::Vector3> Path;
        std::size_t WaypointIndex = 0;
        Engine::f32 RepathTimer = 0.0f;
        System::Math::Vector3 LastGoal{ 0.0f, 0.0f, 0.0f };
        bool HasLastGoal = false;
        Engine::f32 StrafeSignOverride = 0.0f;
    };

    struct EnemyFormationRuntime
    {
        Engine::f32 VisualTimer = 0.0f;
        Engine::f32 OrbitPhase = 0.0f;
        Engine::f32 OrbitSpeedCur = 1.0f;
        Engine::f32 HandBlend = 0.0f;
        Engine::f32 EnrageBlend = 0.0f;
        Engine::f32 FlashPulseTimer = 0.0f;
        Engine::f32 FallVelocityY = 0.0f;
        Engine::f32 GroundY = 0.0f;
        Engine::f32 SweepSign = 1.0f;
        Engine::f32 WindupArcAccum = 0.0f;
        Engine::f32 RecoveryFxAccum = 0.0f;
        Engine::f32 WeaponSparkAccum = 0.0f;
        Engine::i32 LastMultiStep = -1;
        Engine::i32 LastImpactStep = -1;
        bool FallenLanded = false;
        bool DeathDisintegrationFired = false;
        bool WasEnragedFxFired = false;
        bool JustDodgeFlashFired = false;
        bool WasActiveImpactFired = false;
        bool ChainFollowupUsed = false;
        bool IsChainSecondHit = false;
        System::Math::Vector3 LockedTargetPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 AttackForwardDir{ 0.0f, 0.0f, 1.0f };
        System::Math::Vector3 AttackRightDir{ 1.0f, 0.0f, 0.0f };
        System::Math::Vector3 HandWorldPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 HandSecondaryPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 CoreBottomCol{ 0.03f, 0.09f, 0.34f };
        System::Math::Vector3 CoreMidCol{ 0.08f, 0.62f, 0.96f };
        System::Math::Vector3 CoreTopCol{ 0.68f, 0.96f, 1.00f };
        Engine::f32 CoreGlow = 1.65f;
        std::vector<System::Math::Vector3> OrbitPoints;
        std::vector<System::Math::Vector3> WeaponPoints;
        std::vector<System::Math::Vector3> ActiveHitCenters;
    };

    struct EnemyRuntimeState
    {
        Engine::Animation::AnimationNotifySystem NotifySystem;
        EnemyAttackPhase Phase = EnemyAttackPhase::None;
        Engine::f32 PhaseTimer = 0.0f;
        Engine::f32 PhaseDuration = 0.0f;
        std::string ActiveActionId;
        std::string LastActionId;
        Engine::Animation::ActionAsset CurrentAction{};
        bool HasCustomAction = false;
        bool PeakWarningFired = false;

        EnemyNavCache Nav{};
        EnemyFormationRuntime Formation{};
    };
} // namespace Game
