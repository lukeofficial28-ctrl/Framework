#pragma once

#include "System/Core/CoreTypes.h"

#include <string>
#include <vector>

namespace Engine::AI
{
    enum class EStateTreeRunStatus : u8
    {
        Unset = 0,
        Running,
        Succeeded,
        Failed
    };

    enum class EStateTreeTransitionTrigger : u8
    {
        OnStateCompleted = 0,
        OnStateSucceeded,
        OnStateFailed,
        OnTick,
        OnEvent
    };

    enum class EStateTreeSelectionBehavior : u8
    {
        TryEnterState = 0,
        TrySelectChildrenInOrder,
        TryFollowTransitions
    };

    struct StateTreeEvent
    {
        std::string Tag;
        f32 PayloadFloat = 0.0f;
    };

    struct StateTreeConditionDesc
    {
        std::string Type = "HasTarget";
        bool Invert = false;
        f32 Threshold = 0.0f;
        bool BoolParam = false;
        std::string StringParam;
    };

    struct StateTreeTaskDesc
    {
        std::string Type = "Idle";
        f32 SpeedMultiplier = 1.0f;
        f32 AcceptanceRadius = 0.0f;
        f32 DurationSec = 1.0f;
        f32 TurnSpeed = 8.0f;
        std::string StringParam;
    };

    struct StateTreeTransition
    {
        EStateTreeTransitionTrigger Trigger = EStateTreeTransitionTrigger::OnStateCompleted;
        std::string EventTag;
        std::string TargetStateId;
        i32 Priority = 0;
        std::vector<StateTreeConditionDesc> Conditions;
    };

    struct StateTreeNode
    {
        std::string Id;
        std::string Name;
        std::string ParentId;
        EStateTreeSelectionBehavior SelectionBehavior = EStateTreeSelectionBehavior::TryEnterState;

        std::vector<StateTreeConditionDesc> EnterConditions;
        std::vector<StateTreeTaskDesc> Tasks;
        std::vector<StateTreeTransition> Transitions;

        // Cached hierarchy indices populated by StateTreeAsset::BuildHierarchy()
        i32 ParentIndex = -1;
        std::vector<i32> ChildIndices;
    };

    [[nodiscard]] inline const char* RunStatusToString(EStateTreeRunStatus status) noexcept
    {
        switch (status)
        {
        case EStateTreeRunStatus::Running:   return "Running";
        case EStateTreeRunStatus::Succeeded: return "Succeeded";
        case EStateTreeRunStatus::Failed:    return "Failed";
        default:                             return "Unset";
        }
    }

    [[nodiscard]] inline const char* TriggerToString(EStateTreeTransitionTrigger trigger) noexcept
    {
        switch (trigger)
        {
        case EStateTreeTransitionTrigger::OnStateCompleted: return "OnStateCompleted";
        case EStateTreeTransitionTrigger::OnStateSucceeded: return "OnStateSucceeded";
        case EStateTreeTransitionTrigger::OnStateFailed:    return "OnStateFailed";
        case EStateTreeTransitionTrigger::OnTick:           return "OnTick";
        case EStateTreeTransitionTrigger::OnEvent:          return "OnEvent";
        default:                                            return "OnStateCompleted";
        }
    }

    [[nodiscard]] inline EStateTreeTransitionTrigger StringToTrigger(const std::string& s) noexcept
    {
        if (s == "OnStateSucceeded") return EStateTreeTransitionTrigger::OnStateSucceeded;
        if (s == "OnStateFailed")    return EStateTreeTransitionTrigger::OnStateFailed;
        if (s == "OnTick")           return EStateTreeTransitionTrigger::OnTick;
        if (s == "OnEvent")          return EStateTreeTransitionTrigger::OnEvent;
        return EStateTreeTransitionTrigger::OnStateCompleted;
    }

    [[nodiscard]] inline const char* SelectionBehaviorToString(EStateTreeSelectionBehavior b) noexcept
    {
        switch (b)
        {
        case EStateTreeSelectionBehavior::TrySelectChildrenInOrder: return "TrySelectChildrenInOrder";
        case EStateTreeSelectionBehavior::TryFollowTransitions:     return "TryFollowTransitions";
        default:                                                    return "TryEnterState";
        }
    }

    [[nodiscard]] inline EStateTreeSelectionBehavior StringToSelectionBehavior(const std::string& s) noexcept
    {
        if (s == "TrySelectChildrenInOrder") return EStateTreeSelectionBehavior::TrySelectChildrenInOrder;
        if (s == "TryFollowTransitions")     return EStateTreeSelectionBehavior::TryFollowTransitions;
        return EStateTreeSelectionBehavior::TryEnterState;
    }
} // namespace Engine::AI
