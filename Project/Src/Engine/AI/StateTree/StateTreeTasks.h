#pragma once

#include "Engine/AI/StateTree/StateTreeContext.h"
#include "Engine/AI/StateTree/StateTreeTypes.h"

#include <functional>
#include <memory>
#include <string_view>

namespace Engine::AI
{
    // Base interface for Unreal-style StateTree Tasks.
    // Multiple tasks inside a state execute in parallel and report Running / Succeeded / Failed.
    class IStateTreeTask
    {
    public:
        virtual ~IStateTreeTask() = default;

        virtual EStateTreeRunStatus EnterState(StateTreeContext& /*ctx*/) { return EStateTreeRunStatus::Running; }
        virtual EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) = 0;
        virtual void ExitState(StateTreeContext& /*ctx*/) {}
        [[nodiscard]] virtual const char* GetTypeName() const noexcept = 0;
    };

    // Generic Engine-layer built-in tasks (zero dependency on Application layer).
    class IdleTask final : public IStateTreeTask
    {
    public:
        EStateTreeRunStatus EnterState(StateTreeContext& ctx) override;
        EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "Idle"; }
    };

    class PatrolTask final : public IStateTreeTask
    {
    public:
        explicit PatrolTask(f32 speedMult) : m_speedMult(speedMult) {}
        EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "Patrol"; }
    private:
        f32 m_speedMult = 0.35f;
        f32 m_phase = 0.0f;
    };

    class WaitTask final : public IStateTreeTask
    {
    public:
        explicit WaitTask(f32 durationSec) : m_durationSec(durationSec) {}
        EStateTreeRunStatus EnterState(StateTreeContext& ctx) override;
        EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "Wait"; }
    private:
        f32 m_durationSec = 1.0f;
        f32 m_elapsed = 0.0f;
    };

    class DeadTask final : public IStateTreeTask
    {
    public:
        EStateTreeRunStatus EnterState(StateTreeContext& ctx) override;
        EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "Dead"; }
    };

    // Extensible factory registry allowing Application-layer modules to register
    // game-specific StateTree tasks without introducing upward dependencies in Engine.
    using StateTreeTaskFactoryFn = std::function<std::unique_ptr<IStateTreeTask>(const StateTreeTaskDesc&)>;

    void RegisterStateTreeTaskFactory(std::string_view typeName, StateTreeTaskFactoryFn factory);
    [[nodiscard]] std::unique_ptr<IStateTreeTask> CreateStateTreeTask(const StateTreeTaskDesc& desc);
} // namespace Engine::AI
