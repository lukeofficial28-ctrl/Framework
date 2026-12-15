#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Engine/AI/StateTree/StateTreeAsset.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Engine/Scene/World.h"

#include <string>

namespace Editor
{
    // Real-time Unreal Engine style StateTree Visualizer & JSON Editor.
    // Displays active hierarchical states, live EnterCondition pass/fail badges,
    // parallel task statuses, transition logs, and allows live editing + JSON save.
    class StateTreeEditorWindow final
    {
    public:
        void Draw(
            Engine::Scene::World& world,
            Engine::Scene::EntityId selectedEntity,
            Game::EnemyAISystem& enemyAISystem);

    private:
        void DrawTreeNodeRecursive(
            Engine::AI::StateTreeAsset& asset,
            Engine::i32 nodeIndex,
            const Engine::AI::StateTreeRunner* liveRunner);

        void DrawSelectedNodeInspector(Engine::AI::StateTreeAsset& asset);

        std::string m_activeAssetPath = "Assets/Data/AI/st_enemy_warrior.json";
        Engine::i32 m_selectedNodeIndex = 0;
        std::string m_statusMessage;
    };
} // namespace Editor

#endif // WITH_EDITOR
