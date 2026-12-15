#include "Application/Scripts/Character/Enemies/EnemyBase.h"

namespace Game
{
    void EnemyBase::InitializeFromEntity(const Engine::Scene::EntityRecord& entity)
    {
        BindEntity(entity.Id);
        m_aggroRange = entity.EnemyAI.AggroRange;
        m_attackRange = entity.EnemyAI.AttackRange;
        m_moveSpeed = entity.EnemyAI.MoveSpeed;
        m_attackCooldown = entity.EnemyAI.AttackCooldown;
    }

    void EnemyBase::InitializeStateTree(std::shared_ptr<const Engine::AI::StateTreeAsset> asset)
    {
        m_stateTreeRunner.Initialize(std::move(asset));
    }

    void EnemyBase::SendStateTreeEvent(const std::string& eventTag, Engine::f32 payload)
    {
        m_stateTreeRunner.SendEvent({ eventTag, payload });
    }

    void EnemyBase::OnDamaged(Engine::Scene::World& world)
    {
        if (auto* entity = GetEntity(world))
        {
            entity->EnemyAI.IsHitReacting = true;
        }
        m_stateTreeRunner.SendEvent({ "OnStaggered", 0.0f });
    }

    void EnemyBase::OnDeath(Engine::Scene::World& world)
    {
        if (auto* entity = GetEntity(world))
        {
            entity->EnemyAI.IsAttacking = false;
            entity->EnemyAI.IsHitReacting = false;
            entity->EnemyAI.CurrentAttackPhase = 0;
        }
        m_stateTreeRunner.SendEvent({ "OnDeath", 0.0f });
    }
} // namespace Game
