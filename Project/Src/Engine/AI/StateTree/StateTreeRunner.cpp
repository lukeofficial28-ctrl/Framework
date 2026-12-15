#include "Engine/AI/StateTree/StateTreeRunner.h"

#include <algorithm>

namespace Engine::AI
{
    void StateTreeRunner::Initialize(std::shared_ptr<const StateTreeAsset> asset)
    {
        m_asset = std::move(asset);
        m_activePath.clear();
        m_activeFrames.clear();
        m_eventQueue.clear();
        m_conditionTraces.clear();
        m_taskTraces.clear();
        m_transitionLog.clear();
        m_lastNodeEnterResult.clear();
        m_stateElapsedTime = 0.0f;
        m_lastRunStatus = EStateTreeRunStatus::Unset;
    }

    void StateTreeRunner::Reset(StateTreeContext* exitCtx)
    {
        if (exitCtx)
        {
            ExitAllStates(*exitCtx);
        }
        else
        {
            m_activePath.clear();
            m_activeFrames.clear();
        }
        m_eventQueue.clear();
        m_conditionTraces.clear();
        m_taskTraces.clear();
        m_lastNodeEnterResult.clear();
        m_stateElapsedTime = 0.0f;
        m_lastRunStatus = EStateTreeRunStatus::Unset;
    }

    void StateTreeRunner::SendEvent(const StateTreeEvent& ev)
    {
        if (m_eventQueue.size() < 16)
        {
            m_eventQueue.push_back(ev);
        }
    }

    std::string StateTreeRunner::GetActiveLeafStateId() const
    {
        if (!m_asset || m_activePath.empty())
        {
            return "None";
        }
        const i32 leafIdx = m_activePath.back();
        if (leafIdx < 0 || leafIdx >= static_cast<i32>(m_asset->Nodes.size()))
        {
            return "None";
        }
        return m_asset->Nodes[static_cast<std::size_t>(leafIdx)].Id;
    }

    std::string StateTreeRunner::GetActivePathString() const
    {
        if (!m_asset || m_activePath.empty())
        {
            return "None";
        }
        std::string out;
        for (std::size_t i = 0; i < m_activePath.size(); ++i)
        {
            const i32 idx = m_activePath[i];
            if (idx >= 0 && idx < static_cast<i32>(m_asset->Nodes.size()))
            {
                if (!out.empty()) out += " > ";
                out += m_asset->Nodes[static_cast<std::size_t>(idx)].Name;
            }
        }
        return out;
    }

    bool StateTreeRunner::EvaluateConditions(
        const std::string& stateId,
        const std::vector<StateTreeConditionDesc>& conditions,
        const StateTreeContext& ctx)
    {
        bool allPassed = true;
        for (const auto& cond : conditions)
        {
            const bool ok = EvaluateStateTreeCondition(cond, ctx);
            m_conditionTraces.push_back({ stateId, cond.Type, cond.Invert, ok });
            if (!ok)
            {
                allPassed = false;
            }
        }
        return allPassed;
    }

    bool StateTreeRunner::SelectStateBranch(i32 startNodeIndex, const StateTreeContext& ctx, std::vector<i32>& outPath)
    {
        if (!m_asset || startNodeIndex < 0 || startNodeIndex >= static_cast<i32>(m_asset->Nodes.size()))
        {
            return false;
        }
        const auto& node = m_asset->Nodes[static_cast<std::size_t>(startNodeIndex)];

        const bool enterOk = EvaluateConditions(node.Id, node.EnterConditions, ctx);
        m_lastNodeEnterResult[node.Id] = enterOk;
        if (!enterOk)
        {
            return false;
        }

        outPath.push_back(startNodeIndex);

        if (node.SelectionBehavior == EStateTreeSelectionBehavior::TrySelectChildrenInOrder && !node.ChildIndices.empty())
        {
            for (i32 childIdx : node.ChildIndices)
            {
                std::vector<i32> childPath;
                if (SelectStateBranch(childIdx, ctx, childPath))
                {
                    outPath.insert(outPath.end(), childPath.begin(), childPath.end());
                    return true;
                }
            }
            outPath.pop_back();
            return false;
        }

        return true;
    }

    void StateTreeRunner::ExitAllStates(StateTreeContext& ctx)
    {
        // Exit bottom-up (leaf -> root) just like Unreal Engine StateTree
        for (auto it = m_activeFrames.rbegin(); it != m_activeFrames.rend(); ++it)
        {
            for (auto& task : it->Tasks)
            {
                if (task)
                {
                    task->ExitState(ctx);
                }
            }
        }
        m_activeFrames.clear();
        m_activePath.clear();
    }

    void StateTreeRunner::RecordTransition(f32 timestampSec, const std::string& fromId, const std::string& toId, const std::string& reason)
    {
        m_transitionLog.push_front({ timestampSec, fromId, toId, reason });
        while (m_transitionLog.size() > 24)
        {
            m_transitionLog.pop_back();
        }
    }

    void StateTreeRunner::EnterBranch(const std::vector<i32>& newPath, StateTreeContext& ctx, const std::string& reason)
    {
        const std::string fromId = GetActiveLeafStateId();
        ExitAllStates(ctx);

        m_activePath = newPath;
        m_stateElapsedTime = 0.0f;
        ctx.StateElapsedTime = 0.0f;

        for (i32 nodeIdx : m_activePath)
        {
            if (nodeIdx < 0 || nodeIdx >= static_cast<i32>(m_asset->Nodes.size()))
            {
                continue;
            }
            const auto& node = m_asset->Nodes[static_cast<std::size_t>(nodeIdx)];
            ActiveStateFrame frame{};
            frame.NodeIndex = nodeIdx;
            frame.Tasks.reserve(node.Tasks.size());
            frame.TaskStatuses.reserve(node.Tasks.size());

            for (const auto& tDesc : node.Tasks)
            {
                auto task = CreateStateTreeTask(tDesc);
                const EStateTreeRunStatus enterStatus = task ? task->EnterState(ctx) : EStateTreeRunStatus::Failed;
                frame.Tasks.push_back(std::move(task));
                frame.TaskStatuses.push_back(enterStatus);
            }
            m_activeFrames.push_back(std::move(frame));
        }

        RecordTransition(ctx.BattleElapsedSec, fromId, GetActiveLeafStateId(), reason);
    }

    bool StateTreeRunner::TryProcessTransitions(EStateTreeRunStatus tickStatus, StateTreeContext& ctx)
    {
        if (!m_asset || m_activePath.empty())
        {
            return false;
        }

        // Collect candidate transitions across active states (bottom-up: leaf has natural precedence, plus priority sorting)
        struct Candidate
        {
            const StateTreeTransition* Transition = nullptr;
            std::string SourceId;
            std::string Reason;
        };
        std::vector<Candidate> candidates;

        // 1. Event-triggered transitions
        for (const auto& ev : m_eventQueue)
        {
            for (auto it = m_activePath.rbegin(); it != m_activePath.rend(); ++it)
            {
                const auto& node = m_asset->Nodes[static_cast<std::size_t>(*it)];
                for (const auto& tr : node.Transitions)
                {
                    if (tr.Trigger == EStateTreeTransitionTrigger::OnEvent && tr.EventTag == ev.Tag)
                    {
                        candidates.push_back({ &tr, node.Id, "Event:" + ev.Tag });
                    }
                }
            }
        }
        m_eventQueue.clear();

        // 2. Completion / Tick transitions
        for (auto it = m_activePath.rbegin(); it != m_activePath.rend(); ++it)
        {
            const auto& node = m_asset->Nodes[static_cast<std::size_t>(*it)];
            for (const auto& tr : node.Transitions)
            {
                bool triggerMatched = false;
                std::string reason;
                switch (tr.Trigger)
                {
                case EStateTreeTransitionTrigger::OnStateCompleted:
                    triggerMatched = (tickStatus == EStateTreeRunStatus::Succeeded || tickStatus == EStateTreeRunStatus::Failed);
                    reason = "OnStateCompleted";
                    break;
                case EStateTreeTransitionTrigger::OnStateSucceeded:
                    triggerMatched = (tickStatus == EStateTreeRunStatus::Succeeded);
                    reason = "OnStateSucceeded";
                    break;
                case EStateTreeTransitionTrigger::OnStateFailed:
                    triggerMatched = (tickStatus == EStateTreeRunStatus::Failed);
                    reason = "OnStateFailed";
                    break;
                case EStateTreeTransitionTrigger::OnTick:
                    triggerMatched = true;
                    reason = "OnTick";
                    break;
                case EStateTreeTransitionTrigger::OnEvent:
                default:
                    break;
                }
                if (triggerMatched)
                {
                    candidates.push_back({ &tr, node.Id, reason });
                }
            }
        }

        std::stable_sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
        {
            return a.Transition->Priority > b.Transition->Priority;
        });

        for (const auto& cand : candidates)
        {
            if (!EvaluateConditions(cand.SourceId + "->" + cand.Transition->TargetStateId, cand.Transition->Conditions, ctx))
            {
                continue;
            }
            const i32 targetIdx = m_asset->FindNodeIndex(cand.Transition->TargetStateId);
            if (targetIdx < 0)
            {
                continue;
            }

            // Build full path from Root down to targetIdx, then select children if target is a composite node
            std::vector<i32> targetSubPath;
            if (!SelectStateBranch(targetIdx, ctx, targetSubPath))
            {
                continue;
            }

            std::vector<i32> fullPath;
            i32 ancestor = m_asset->Nodes[static_cast<std::size_t>(targetIdx)].ParentIndex;
            std::vector<i32> ancestors;
            while (ancestor >= 0)
            {
                ancestors.push_back(ancestor);
                ancestor = m_asset->Nodes[static_cast<std::size_t>(ancestor)].ParentIndex;
            }
            std::reverse(ancestors.begin(), ancestors.end());
            fullPath.insert(fullPath.end(), ancestors.begin(), ancestors.end());
            fullPath.insert(fullPath.end(), targetSubPath.begin(), targetSubPath.end());

            // Avoid redundant self-reentry on OnTick when already in the exact same branch
            if (cand.Transition->Trigger == EStateTreeTransitionTrigger::OnTick && fullPath == m_activePath)
            {
                continue;
            }

            EnterBranch(fullPath, ctx, cand.Reason);
            return true;
        }

        return false;
    }

    void StateTreeRunner::Tick(StateTreeContext& ctx)
    {
        if (!IsInitialized())
        {
            return;
        }

        m_conditionTraces.clear();
        m_taskTraces.clear();

        // 1. Initial state selection if no active branch
        if (m_activePath.empty())
        {
            const i32 rootIdx = m_asset->FindRootIndex();
            std::vector<i32> initialPath;
            if (SelectStateBranch(rootIdx, ctx, initialPath))
            {
                EnterBranch(initialPath, ctx, "InitialSelect");
            }
            else
            {
                return;
            }
        }

        m_stateElapsedTime += ctx.DeltaTime;
        ctx.StateElapsedTime = m_stateElapsedTime;

        // 2. Tick all tasks across active states in parallel (Root -> Leaf)
        EStateTreeRunStatus aggregateStatus = EStateTreeRunStatus::Running;
        bool anyFailed = false;
        bool anySucceeded = false;

        for (auto& frame : m_activeFrames)
        {
            const std::string& stateId = m_asset->Nodes[static_cast<std::size_t>(frame.NodeIndex)].Id;
            for (std::size_t ti = 0; ti < frame.Tasks.size(); ++ti)
            {
                auto& task = frame.Tasks[ti];
                if (!task) continue;
                EStateTreeRunStatus st = frame.TaskStatuses[ti];
                if (st == EStateTreeRunStatus::Running || st == EStateTreeRunStatus::Unset)
                {
                    st = task->Tick(ctx, ctx.DeltaTime);
                    frame.TaskStatuses[ti] = st;
                }
                m_taskTraces.push_back({ stateId, task->GetTypeName(), st });
                if (st == EStateTreeRunStatus::Failed) anyFailed = true;
                else if (st == EStateTreeRunStatus::Succeeded) anySucceeded = true;
            }
        }

        if (anyFailed) aggregateStatus = EStateTreeRunStatus::Failed;
        else if (anySucceeded) aggregateStatus = EStateTreeRunStatus::Succeeded;
        m_lastRunStatus = aggregateStatus;

        // 3. Evaluate Event / Completion / Tick transitions
        TryProcessTransitions(aggregateStatus, ctx);
    }
} // namespace Engine::AI
