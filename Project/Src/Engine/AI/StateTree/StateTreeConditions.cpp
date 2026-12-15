#include "Engine/AI/StateTree/StateTreeConditions.h"
#include "Engine/Scene/World.h"

#include <algorithm>

namespace Engine::AI
{
    namespace
    {
        f32 ResolveDynamicRange(f32 explicitThreshold, const std::string& rangeKey, const StateTreeContext& ctx) noexcept
        {
            if (explicitThreshold > 0.0f)
            {
                return explicitThreshold;
            }
            if (!ctx.OwnerEntity)
            {
                return 3.0f;
            }
            if (rangeKey == "AggroRange")
            {
                return ctx.OwnerEntity->EnemyAI.AggroRange;
            }
            if (rangeKey == "AttackRange")
            {
                return ctx.OwnerEntity->EnemyAI.AttackRange;
            }
            if (rangeKey == "PreferredDistance")
            {
                return std::max(ctx.OwnerEntity->EnemyAI.AttackRange * 1.45f, 3.6f);
            }
            return ctx.OwnerEntity->EnemyAI.AttackRange;
        }
    } // namespace

    bool DistanceLessThanCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        if (!ctx.HasTarget)
        {
            return false;
        }
        const f32 limit = ResolveDynamicRange(m_threshold, m_rangeKey, ctx);
        return ctx.DistanceToTarget <= limit;
    }

    bool DistanceGreaterThanCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        if (!ctx.HasTarget)
        {
            return false;
        }
        const f32 limit = ResolveDynamicRange(m_threshold, m_rangeKey, ctx);
        return ctx.DistanceToTarget > limit;
    }

    bool HasTargetCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        if (!ctx.HasTarget)
        {
            return false;
        }
        return !m_requireInSight || ctx.TargetInSight;
    }

    bool CooldownReadyCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.CanAttack && (ctx.ForceAttackNow || ctx.AttackCooldownRemaining <= 0.0f);
    }

    bool HealthBelowCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.OwnerHealthRatio <= m_ratioThreshold;
    }

    bool IsStaggeredCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.IsStaggered;
    }

    bool IsDeadCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.IsDead;
    }

    bool HasCombatTokenCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.ForceAttackNow || ctx.HasCombatToken;
    }

    bool ForceAttackCondition::TestCondition(const StateTreeContext& ctx) const noexcept
    {
        return ctx.ForceAttackNow;
    }

    std::unique_ptr<IStateTreeCondition> CreateStateTreeCondition(const StateTreeConditionDesc& desc)
    {
        if (desc.Type == "DistanceLessThan")    return std::make_unique<DistanceLessThanCondition>(desc.Threshold, desc.StringParam);
        if (desc.Type == "DistanceGreaterThan") return std::make_unique<DistanceGreaterThanCondition>(desc.Threshold, desc.StringParam);
        if (desc.Type == "HasTarget")           return std::make_unique<HasTargetCondition>(desc.BoolParam);
        if (desc.Type == "CooldownReady")       return std::make_unique<CooldownReadyCondition>();
        if (desc.Type == "HealthBelow")         return std::make_unique<HealthBelowCondition>(desc.Threshold);
        if (desc.Type == "IsStaggered")         return std::make_unique<IsStaggeredCondition>();
        if (desc.Type == "IsDead")              return std::make_unique<IsDeadCondition>();
        if (desc.Type == "HasCombatToken")      return std::make_unique<HasCombatTokenCondition>();
        if (desc.Type == "ForceAttack")         return std::make_unique<ForceAttackCondition>();
        return std::make_unique<HasTargetCondition>(false);
    }

    bool EvaluateStateTreeCondition(const StateTreeConditionDesc& desc, const StateTreeContext& ctx) noexcept
    {
        bool raw = false;
        if (desc.Type == "DistanceLessThan")
        {
            raw = DistanceLessThanCondition(desc.Threshold, desc.StringParam).TestCondition(ctx);
        }
        else if (desc.Type == "DistanceGreaterThan")
        {
            raw = DistanceGreaterThanCondition(desc.Threshold, desc.StringParam).TestCondition(ctx);
        }
        else if (desc.Type == "HasTarget")
        {
            raw = HasTargetCondition(desc.BoolParam).TestCondition(ctx);
        }
        else if (desc.Type == "CooldownReady")
        {
            raw = CooldownReadyCondition().TestCondition(ctx);
        }
        else if (desc.Type == "HealthBelow")
        {
            raw = HealthBelowCondition(desc.Threshold).TestCondition(ctx);
        }
        else if (desc.Type == "IsStaggered")
        {
            raw = IsStaggeredCondition().TestCondition(ctx);
        }
        else if (desc.Type == "IsDead")
        {
            raw = IsDeadCondition().TestCondition(ctx);
        }
        else if (desc.Type == "HasCombatToken")
        {
            raw = HasCombatTokenCondition().TestCondition(ctx);
        }
        else if (desc.Type == "ForceAttack")
        {
            raw = ForceAttackCondition().TestCondition(ctx);
        }
        return desc.Invert ? !raw : raw;
    }
} // namespace Engine::AI
