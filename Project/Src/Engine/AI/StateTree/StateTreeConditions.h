#pragma once

#include "Engine/AI/StateTree/StateTreeContext.h"
#include "Engine/AI/StateTree/StateTreeTypes.h"

#include <memory>

namespace Engine::AI
{
    // Base interface for Unreal-style StateTree Enter & Transition Conditions.
    class IStateTreeCondition
    {
    public:
        virtual ~IStateTreeCondition() = default;
        [[nodiscard]] virtual bool TestCondition(const StateTreeContext& ctx) const noexcept = 0;
        [[nodiscard]] virtual const char* GetTypeName() const noexcept = 0;
    };

    class DistanceLessThanCondition final : public IStateTreeCondition
    {
    public:
        DistanceLessThanCondition(f32 threshold, std::string rangeKey)
            : m_threshold(threshold), m_rangeKey(std::move(rangeKey)) {}
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "DistanceLessThan"; }
    private:
        f32 m_threshold = 0.0f;
        std::string m_rangeKey;
    };

    class DistanceGreaterThanCondition final : public IStateTreeCondition
    {
    public:
        DistanceGreaterThanCondition(f32 threshold, std::string rangeKey)
            : m_threshold(threshold), m_rangeKey(std::move(rangeKey)) {}
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "DistanceGreaterThan"; }
    private:
        f32 m_threshold = 0.0f;
        std::string m_rangeKey;
    };

    class HasTargetCondition final : public IStateTreeCondition
    {
    public:
        explicit HasTargetCondition(bool requireInSight) : m_requireInSight(requireInSight) {}
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "HasTarget"; }
    private:
        bool m_requireInSight = false;
    };

    class CooldownReadyCondition final : public IStateTreeCondition
    {
    public:
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "CooldownReady"; }
    };

    class HealthBelowCondition final : public IStateTreeCondition
    {
    public:
        explicit HealthBelowCondition(f32 ratioThreshold) : m_ratioThreshold(ratioThreshold) {}
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "HealthBelow"; }
    private:
        f32 m_ratioThreshold = 0.5f;
    };

    class IsStaggeredCondition final : public IStateTreeCondition
    {
    public:
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "IsStaggered"; }
    };

    class IsDeadCondition final : public IStateTreeCondition
    {
    public:
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "IsDead"; }
    };

    class HasCombatTokenCondition final : public IStateTreeCondition
    {
    public:
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "HasCombatToken"; }
    };

    class ForceAttackCondition final : public IStateTreeCondition
    {
    public:
        [[nodiscard]] bool TestCondition(const StateTreeContext& ctx) const noexcept override;
        [[nodiscard]] const char* GetTypeName() const noexcept override { return "ForceAttack"; }
    };

    // Instantiates & evaluates a StateTreeConditionDesc (applying Invert flag cleanly).
    [[nodiscard]] std::unique_ptr<IStateTreeCondition> CreateStateTreeCondition(const StateTreeConditionDesc& desc);
    [[nodiscard]] bool EvaluateStateTreeCondition(const StateTreeConditionDesc& desc, const StateTreeContext& ctx) noexcept;
} // namespace Engine::AI
