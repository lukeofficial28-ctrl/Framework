#include "Engine/AI/StateTree/StateTreeTasks.h"
#include "Engine/Scene/World.h"

#include <algorithm>
#include <mutex>
#include <string>
#include <unordered_map>

namespace Engine::AI
{
    namespace
    {
        struct TaskFactoryRegistry
        {
            std::mutex Mutex;
            std::unordered_map<std::string, StateTreeTaskFactoryFn> Factories;
        };

        TaskFactoryRegistry& GetTaskFactoryRegistry()
        {
            static TaskFactoryRegistry registry;
            return registry;
        }
    } // namespace

    EStateTreeRunStatus IdleTask::EnterState(StateTreeContext& ctx)
    {
        if (ctx.OwnerEntity && !ctx.IdleClipName.empty() && ctx.OwnerEntity->Animator.ActiveClipName != ctx.IdleClipName)
        {
            ctx.OwnerEntity->Animator.CrossFadeTo(ctx.IdleClipName, 0.15f, true, 0.0f);
        }
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus IdleTask::Tick(StateTreeContext& ctx, f32 /*deltaTime*/)
    {
        if (ctx.OwnerEntity && !ctx.IdleClipName.empty() && ctx.OwnerEntity->Animator.ActiveClipName != ctx.IdleClipName)
        {
            ctx.OwnerEntity->Animator.CrossFadeTo(ctx.IdleClipName, 0.15f, true, 0.0f);
        }
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus PatrolTask::Tick(StateTreeContext& /*ctx*/, f32 deltaTime)
    {
        // Keep stationary entities calm while updating subtle patrol timer
        m_phase += deltaTime * std::max(0.1f, m_speedMult);
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus WaitTask::EnterState(StateTreeContext& /*ctx*/)
    {
        m_elapsed = 0.0f;
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus WaitTask::Tick(StateTreeContext& /*ctx*/, f32 deltaTime)
    {
        m_elapsed += deltaTime;
        if (m_elapsed >= std::max(0.05f, m_durationSec))
        {
            return EStateTreeRunStatus::Succeeded;
        }
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus DeadTask::EnterState(StateTreeContext& ctx)
    {
        if (ctx.OwnerEntity)
        {
            ctx.OwnerEntity->EnemyAI.IsAttacking = false;
            ctx.OwnerEntity->EnemyAI.IsHitReacting = false;
            ctx.OwnerEntity->EnemyAI.CurrentAttackPhase = 0;
        }
        return EStateTreeRunStatus::Running;
    }

    EStateTreeRunStatus DeadTask::Tick(StateTreeContext& /*ctx*/, f32 /*deltaTime*/)
    {
        return EStateTreeRunStatus::Running;
    }

    void RegisterStateTreeTaskFactory(std::string_view typeName, StateTreeTaskFactoryFn factory)
    {
        auto& reg = GetTaskFactoryRegistry();
        std::lock_guard<std::mutex> lock(reg.Mutex);
        reg.Factories[std::string(typeName)] = std::move(factory);
    }

    std::unique_ptr<IStateTreeTask> CreateStateTreeTask(const StateTreeTaskDesc& desc)
    {
        {
            auto& reg = GetTaskFactoryRegistry();
            std::lock_guard<std::mutex> lock(reg.Mutex);
            if (auto it = reg.Factories.find(desc.Type); it != reg.Factories.end() && it->second)
            {
                return it->second(desc);
            }
        }

        if (desc.Type == "Idle")   return std::make_unique<IdleTask>();
        if (desc.Type == "Patrol") return std::make_unique<PatrolTask>(desc.SpeedMultiplier);
        if (desc.Type == "Wait")   return std::make_unique<WaitTask>(desc.DurationSec);
        if (desc.Type == "Dead")   return std::make_unique<DeadTask>();
        return std::make_unique<IdleTask>();
    }
} // namespace Engine::AI
