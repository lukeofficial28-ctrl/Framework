#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <string>

namespace Engine::Scene
{
    struct EntityRecord;
    class World;
}

namespace Engine::Rendering
{
    class GPUMesh;
    class MeshLibrary;
    class SceneCamera;
    class ParticlePass;
    class DebugPass;
}

namespace Engine::Audio
{
    class AudioManager;
}

namespace Engine::Animation
{
    struct AnimationClipTimeline;
}

namespace Engine::Serialization
{
    class ActionLibrary;
    struct CombatConfig;
}

namespace Engine::AI
{
    // Shared Execution Context passed across all StateTree Conditions, Tasks, and Transitions.
    // Remains strictly decoupled from Application-layer types; game-specific systems pass
    // their typed runtime state through the opaque UserContext pointer.
    struct StateTreeContext
    {
        // Generic entity & target references
        Scene::EntityRecord* OwnerEntity = nullptr;
        Scene::EntityRecord* TargetEntity = nullptr;

        // Engine subsystem pointers
        Scene::World* World = nullptr;
        Rendering::MeshLibrary* MeshLibrary = nullptr;
        const Rendering::GPUMesh* OwnerMesh = nullptr;
        Rendering::SceneCamera* Camera = nullptr;
        Rendering::ParticlePass* ParticlePass = nullptr;
        Rendering::DebugPass* DebugPass = nullptr;
        Audio::AudioManager* AudioManager = nullptr;
        const Serialization::ActionLibrary* ActionLibrary = nullptr;
        const Serialization::CombatConfig* CombatConfig = nullptr;
        const Animation::AnimationClipTimeline* LiveEditorTimeline = nullptr;

        // Opaque application-layer execution context (e.g. Game::EnemyStateTreeUserContext)
        void* UserContext = nullptr;

        template <typename T>
        [[nodiscard]] T* GetUserContext() const noexcept
        {
            return static_cast<T*>(UserContext);
        }

        // Shared blackboard telemetry updated every tick
        f32 DeltaTime = 0.0f;
        f32 BattleElapsedSec = 0.0f;
        f32 StateElapsedTime = 0.0f;
        f32 DistanceToTarget = 9999.0f;
        f32 DirToTargetX = 0.0f;
        f32 DirToTargetZ = 1.0f;
        bool HasTarget = false;
        bool TargetInSight = false;
        f32 OwnerHealthRatio = 1.0f;
        f32 AttackCooldownRemaining = 0.0f;
        bool IsStaggered = false;
        bool IsDead = false;
        bool CanAttack = true;
        bool HasCombatToken = false;
        bool ForceAttackNow = false;
        bool ShowDebugHitBoxes = false;
        bool ClipFinishedThisFrame = false;

        // Combat token tracking shared across all enemies in the frame
        u32* ActiveAttackerTokens = nullptr;
        u32 MaxSimultaneousAttackers = 2;

        // Resolved clip names for owner
        std::string IdleClipName = "Idle";
        std::string MoveClipName = "Run";

        // Output flag set by PlayMontageAndWaitTask when an attack hits the player
        bool PlayerStruckThisFrame = false;
    };
} // namespace Engine::AI
