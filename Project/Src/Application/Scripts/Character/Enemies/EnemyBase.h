#pragma once

#include "Engine/AI/StateTree/StateTreeRunner.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/Enemies/EnemyRuntimeState.h"

#include <memory>
#include <string>

namespace Game
{
    // EnemyBase inherits CharacterBase and holds enemy-specific AI parameters
    // plus its Unreal-style StateTreeRunner component.
    class EnemyBase : public CharacterBase
    {
    public:
        EnemyBase() = default;
        ~EnemyBase() override = default;

        void InitializeFromEntity(const Engine::Scene::EntityRecord& entity);
        void InitializeStateTree(std::shared_ptr<const Engine::AI::StateTreeAsset> asset);

        [[nodiscard]] Engine::f32 GetAggroRange() const noexcept { return m_aggroRange; }
        [[nodiscard]] Engine::f32 GetAttackRange() const noexcept { return m_attackRange; }
        [[nodiscard]] Engine::f32 GetPreferredDistance() const noexcept { return m_preferredDistance; }
        [[nodiscard]] Engine::f32 GetMoveSpeed() const noexcept { return m_moveSpeed; }
        [[nodiscard]] Engine::f32 GetAttackCooldown() const noexcept { return m_attackCooldown; }
        [[nodiscard]] const std::string& GetStateTreeAssetPath() const noexcept { return m_stateTreeAssetPath; }
        void SetStateTreeAssetPath(std::string path) { m_stateTreeAssetPath = std::move(path); }

        [[nodiscard]] EnemyRuntimeState& GetRuntimeState() noexcept { return m_runtimeState; }
        [[nodiscard]] const EnemyRuntimeState& GetRuntimeState() const noexcept { return m_runtimeState; }

        [[nodiscard]] Engine::AI::StateTreeRunner& GetStateTreeRunner() noexcept { return m_stateTreeRunner; }
        [[nodiscard]] const Engine::AI::StateTreeRunner& GetStateTreeRunner() const noexcept { return m_stateTreeRunner; }

        void SendStateTreeEvent(const std::string& eventTag, Engine::f32 payload = 0.0f);

        void OnDamaged(Engine::Scene::World& world) override;
        void OnDeath(Engine::Scene::World& world) override;

    private:
        Engine::f32 m_aggroRange = 16.0f;
        Engine::f32 m_attackRange = 2.6f;
        Engine::f32 m_preferredDistance = 3.6f;
        Engine::f32 m_moveSpeed = 3.2f;
        Engine::f32 m_attackCooldown = 2.0f;
        std::string m_stateTreeAssetPath = "Assets/Data/AI/st_enemy_warrior.json";
        EnemyRuntimeState m_runtimeState{};
        Engine::AI::StateTreeRunner m_stateTreeRunner;
    };
} // namespace Game
