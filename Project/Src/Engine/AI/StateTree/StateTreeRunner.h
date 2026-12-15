#pragma once

#include "Engine/AI/StateTree/StateTreeAsset.h"
#include "Engine/AI/StateTree/StateTreeConditions.h"
#include "Engine/AI/StateTree/StateTreeContext.h"
#include "Engine/AI/StateTree/StateTreeTasks.h"

#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::AI
{
    struct StateTreeConditionTrace
    {
        std::string StateId;
        std::string ConditionType;
        bool Invert = false;
        bool Passed = false;
    };

    struct StateTreeTaskTrace
    {
        std::string StateId;
        std::string TaskType;
        EStateTreeRunStatus Status = EStateTreeRunStatus::Unset;
    };

    struct StateTreeTransitionLogEntry
    {
        f32 TimestampSec = 0.0f;
        std::string FromStateId;
        std::string ToStateId;
        std::string Reason;
    };

    // Runtime execution component owned by each EnemyBase (equivalent to Unreal Engine UStateTreeComponent).
    // Executes hierarchical states, evaluates EnterConditions, runs multiple Tasks in parallel,
    // processes Event/Completion/Tick transitions, and records live debug traces for the Editor.
    class StateTreeRunner final
    {
    public:
        void Initialize(std::shared_ptr<const StateTreeAsset> asset);
        void Reset(StateTreeContext* exitCtx = nullptr);
        void SendEvent(const StateTreeEvent& ev);
        void Tick(StateTreeContext& ctx);

        [[nodiscard]] bool IsInitialized() const noexcept { return m_asset != nullptr && !m_asset->Nodes.empty(); }
        [[nodiscard]] const std::shared_ptr<const StateTreeAsset>& GetAsset() const noexcept { return m_asset; }
        [[nodiscard]] const std::vector<i32>& GetActiveStatePath() const noexcept { return m_activePath; }
        [[nodiscard]] std::string GetActiveLeafStateId() const;
        [[nodiscard]] std::string GetActivePathString() const;
        [[nodiscard]] f32 GetStateElapsedTime() const noexcept { return m_stateElapsedTime; }
        [[nodiscard]] EStateTreeRunStatus GetLastRunStatus() const noexcept { return m_lastRunStatus; }

        // Real-time Editor debugging snapshots
        [[nodiscard]] const std::vector<StateTreeConditionTrace>& GetConditionTraces() const noexcept { return m_conditionTraces; }
        [[nodiscard]] const std::vector<StateTreeTaskTrace>& GetTaskTraces() const noexcept { return m_taskTraces; }
        [[nodiscard]] const std::deque<StateTreeTransitionLogEntry>& GetTransitionLog() const noexcept { return m_transitionLog; }
        [[nodiscard]] const std::unordered_map<std::string, bool>& GetLastNodeEnterResult() const noexcept { return m_lastNodeEnterResult; }

    private:
        struct ActiveStateFrame
        {
            i32 NodeIndex = -1;
            std::vector<std::unique_ptr<IStateTreeTask>> Tasks;
            std::vector<EStateTreeRunStatus> TaskStatuses;
        };

        bool EvaluateConditions(
            const std::string& stateId,
            const std::vector<StateTreeConditionDesc>& conditions,
            const StateTreeContext& ctx);
        bool SelectStateBranch(i32 startNodeIndex, const StateTreeContext& ctx, std::vector<i32>& outPath);
        void EnterBranch(const std::vector<i32>& newPath, StateTreeContext& ctx, const std::string& reason);
        void ExitAllStates(StateTreeContext& ctx);
        bool TryProcessTransitions(EStateTreeRunStatus tickStatus, StateTreeContext& ctx);
        void RecordTransition(f32 timestampSec, const std::string& fromId, const std::string& toId, const std::string& reason);

        std::shared_ptr<const StateTreeAsset> m_asset;
        std::vector<i32> m_activePath;
        std::vector<ActiveStateFrame> m_activeFrames;
        std::deque<StateTreeEvent> m_eventQueue;
        f32 m_stateElapsedTime = 0.0f;
        EStateTreeRunStatus m_lastRunStatus = EStateTreeRunStatus::Unset;

        // Live Editor traces
        std::vector<StateTreeConditionTrace> m_conditionTraces;
        std::vector<StateTreeTaskTrace> m_taskTraces;
        std::deque<StateTreeTransitionLogEntry> m_transitionLog;
        std::unordered_map<std::string, bool> m_lastNodeEnterResult;
    };
} // namespace Engine::AI
