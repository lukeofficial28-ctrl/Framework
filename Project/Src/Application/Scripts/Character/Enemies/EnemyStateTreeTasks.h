#pragma once

#include "Engine/AI/StateTree/StateTreeTasks.h"

namespace Game
{
    class CharacterBase;
    class EnemyBase;
    class EnemyAISystem;
    class CombatSystem;
    class BattleRecordSystem;
    struct EnemyRuntimeState;

    // Application-layer user context attached to Engine::AI::StateTreeContext::UserContext
    // during enemy AI updates.
    struct EnemyStateTreeUserContext
    {
        EnemyBase* OwnerEnemy = nullptr;
        CharacterBase* TargetCharacter = nullptr;
        CombatSystem* Combat = nullptr;
        EnemyAISystem* AISystem = nullptr;
        BattleRecordSystem* BattleRecord = nullptr;
        EnemyRuntimeState* RuntimeState = nullptr;
    };

    // Registers all game-specific enemy StateTree tasks (MoveToTarget, Strafe,
    // RotateToTarget, PlayMontageAndWait, Stagger) with Engine::AI's factory registry.
    // Safe to call multiple times (idempotent).
    void RegisterEnemyStateTreeTasks();
} // namespace Game
