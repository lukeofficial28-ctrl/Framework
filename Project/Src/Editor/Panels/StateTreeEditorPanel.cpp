#include "Editor/Panels/StateTreeEditorPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace Editor
{
    namespace
    {
        bool IsNodeInActivePath(Engine::i32 nodeIdx, const Engine::AI::StateTreeRunner* runner) noexcept
        {
            if (!runner) return false;
            const auto& path = runner->GetActiveStatePath();
            return std::find(path.begin(), path.end(), nodeIdx) != path.end();
        }
    } // namespace

    void StateTreeEditorWindow::Draw(
        Engine::Scene::World& world,
        Engine::Scene::EntityId selectedEntity,
        Game::EnemyAISystem& enemyAISystem)
    {
        if (!ImGui::Begin(WinId::StateTree))
        {
            ImGui::End();
            return;
        }

        auto asset = enemyAISystem.GetStateTreeLibrary().GetOrLoad(m_activeAssetPath);
        if (!asset)
        {
            ImGui::TextDisabled("StateTree アセットが読み込まれていません。");
            ImGui::End();
            return;
        }

        // Resolve live runner for the selected enemy (or first active enemy if none selected)
        const Game::EnemyBase* liveEnemy = nullptr;
        std::string liveEntityName = "なし (プレイ中または単体テスト時にリアルタイム表示)";
        if (selectedEntity.IsValid())
        {
            if (const auto* ent = world.FindEntity(selectedEntity); ent && ent->EnemyAI.Enabled)
            {
                liveEnemy = enemyAISystem.FindEnemyActor(ent->Id.Generation);
                liveEntityName = ent->Name;
            }
        }
        if (!liveEnemy)
        {
            for (const auto& ent : world.GetEntities())
            {
                if (ent.Active && ent.EnemyAI.Enabled && ent.Combat.IsAlive())
                {
                    if (const auto* actor = enemyAISystem.FindEnemyActor(ent.Id.Generation))
                    {
                        liveEnemy = actor;
                        liveEntityName = ent.Name;
                        break;
                    }
                }
            }
        }
        const Engine::AI::StateTreeRunner* liveRunner = liveEnemy ? &liveEnemy->GetStateTreeRunner() : nullptr;

        // Top toolbar
        ImGui::Text("アセット: %s (%s)", asset->Name.c_str(), m_activeAssetPath.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("JSON保存"))
        {
            if (enemyAISystem.GetStateTreeLibrary().SaveAsset(m_activeAssetPath))
            {
                m_statusMessage = "保存しました: " + m_activeAssetPath;
            }
            else
            {
                m_statusMessage = "保存に失敗しました。";
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("再読込"))
        {
            Engine::AI::StateTreeAsset reloaded{};
            if (Engine::AI::StateTreeSerializer::LoadFromFile(asset->AssetPath, reloaded))
            {
                *asset = std::move(reloaded);
                m_statusMessage = "JSONから再読込しました。";
            }
        }
        if (!m_statusMessage.empty())
        {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.35f, 0.92f, 0.65f, 1.0f), "%s", m_statusMessage.c_str());
        }

        // Live Runtime Banner
        ImGui::Separator();
        if (liveRunner && liveRunner->IsInitialized())
        {
            ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.55f, 1.0f),
                "[LIVE] 対象敵: %s | アクティブ経路: %s | 経過: %.2fs | Status: %s",
                liveEntityName.c_str(),
                liveRunner->GetActivePathString().c_str(),
                liveRunner->GetStateElapsedTime(),
                Engine::AI::RunStatusToString(liveRunner->GetLastRunStatus()));
        }
        else
        {
            ImGui::TextDisabled("監視対象: %s (▶ Play または 🎯 この敵を実行 でリアルタイム可視化)", liveEntityName.c_str());
        }
        ImGui::Separator();

        // Split view: Left = Tree Hierarchy & Live Status, Right = Selected Node Inspector & Transition Log
        const float leftWidth = std::max(260.0f, ImGui::GetContentRegionAvail().x * 0.45f);
        ImGui::BeginChild("##STTreePane", ImVec2(leftWidth, 0.0f), true);
        ImGui::TextUnformatted("階層ステートツリー (Hierarchical States)");
        ImGui::Separator();
        const Engine::i32 rootIdx = asset->FindRootIndex();
        if (rootIdx >= 0)
        {
            DrawTreeNodeRecursive(*asset, rootIdx, liveRunner);
        }

        if (liveRunner && !liveRunner->GetConditionTraces().empty())
        {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextUnformatted("直近フレーム 条件判定 (Enter / Transition Conditions)");
            for (const auto& tr : liveRunner->GetConditionTraces())
            {
                const ImVec4 col = tr.Passed
                    ? ImVec4(0.28f, 0.94f, 0.52f, 1.0f)
                    : ImVec4(0.96f, 0.36f, 0.36f, 1.0f);
                ImGui::TextColored(col, "[%s] %s : %s%s",
                    tr.Passed ? "PASS" : "FAIL",
                    tr.StateId.c_str(),
                    tr.Invert ? "!" : "",
                    tr.ConditionType.c_str());
            }
        }
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("##STInspectorPane", ImVec2(0.0f, 0.0f), true);
        DrawSelectedNodeInspector(*asset);

        if (liveRunner)
        {
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextUnformatted("実行中タスク (Parallel Tasks)");
            for (const auto& tk : liveRunner->GetTaskTraces())
            {
                const ImVec4 col = (tk.Status == Engine::AI::EStateTreeRunStatus::Running)
                    ? ImVec4(0.35f, 0.85f, 1.0f, 1.0f)
                    : ((tk.Status == Engine::AI::EStateTreeRunStatus::Succeeded)
                        ? ImVec4(0.35f, 0.95f, 0.55f, 1.0f)
                        : ImVec4(1.0f, 0.40f, 0.35f, 1.0f));
                ImGui::TextColored(col, "  %s :: %s -> %s",
                    tk.StateId.c_str(), tk.TaskType.c_str(), Engine::AI::RunStatusToString(tk.Status));
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextUnformatted("遷移履歴 (Recent Transitions)");
            for (const auto& entry : liveRunner->GetTransitionLog())
            {
                ImGui::TextDisabled("[%.2fs] %s -> %s (%s)",
                    entry.TimestampSec,
                    entry.FromStateId.c_str(),
                    entry.ToStateId.c_str(),
                    entry.Reason.c_str());
            }
        }
        ImGui::EndChild();

        ImGui::End();
    }

    void StateTreeEditorWindow::DrawTreeNodeRecursive(
        Engine::AI::StateTreeAsset& asset,
        Engine::i32 nodeIndex,
        const Engine::AI::StateTreeRunner* liveRunner)
    {
        if (nodeIndex < 0 || nodeIndex >= static_cast<Engine::i32>(asset.Nodes.size()))
        {
            return;
        }
        const auto& node = asset.Nodes[static_cast<std::size_t>(nodeIndex)];
        const bool isActive = IsNodeInActivePath(nodeIndex, liveRunner);
        const bool isSelected = (m_selectedNodeIndex == nodeIndex);

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (node.ChildIndices.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
        if (isSelected) flags |= ImGuiTreeNodeFlags_Selected;

        if (isActive)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.28f, 0.98f, 0.54f, 1.0f));
        }

        char label[256]{};
        std::snprintf(label, sizeof(label), "%s%s  [C:%zu T:%zu Tr:%zu]###st_%d",
            isActive ? "[ACTIVE] " : "",
            node.Name.c_str(),
            node.EnterConditions.size(),
            node.Tasks.size(),
            node.Transitions.size(),
            nodeIndex);

        const bool opened = ImGui::TreeNodeEx(label, flags);
        if (isActive)
        {
            ImGui::PopStyleColor();
        }
        if (ImGui::IsItemClicked())
        {
            m_selectedNodeIndex = nodeIndex;
        }

        if (opened)
        {
            for (Engine::i32 childIdx : node.ChildIndices)
            {
                DrawTreeNodeRecursive(asset, childIdx, liveRunner);
            }
            ImGui::TreePop();
        }
    }

    void StateTreeEditorWindow::DrawSelectedNodeInspector(Engine::AI::StateTreeAsset& asset)
    {
        if (m_selectedNodeIndex < 0 || m_selectedNodeIndex >= static_cast<Engine::i32>(asset.Nodes.size()))
        {
            ImGui::TextDisabled("ステートを選択してください。");
            return;
        }

        auto& node = asset.Nodes[static_cast<std::size_t>(m_selectedNodeIndex)];
        ImGui::Text("選択ステート: %s (ID: %s)", node.Name.c_str(), node.Id.c_str());

        int selBehavior = static_cast<int>(node.SelectionBehavior);
        const char* behaviors[] = { "TryEnterState", "TrySelectChildrenInOrder", "TryFollowTransitions" };
        if (ImGui::Combo("選択挙動", &selBehavior, behaviors, IM_ARRAYSIZE(behaviors)))
        {
            node.SelectionBehavior = static_cast<Engine::AI::EStateTreeSelectionBehavior>(selBehavior);
        }

        // Enter Conditions
        if (ImGui::CollapsingHeader("Enter Conditions (遷移条件)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            static constexpr const char* kCondTypes[] = {
                "HasTarget", "DistanceLessThan", "DistanceGreaterThan",
                "CooldownReady", "HealthBelow", "IsStaggered", "IsDead", "HasCombatToken", "ForceAttack"
            };
            int removeCondIdx = -1;
            for (std::size_t i = 0; i < node.EnterConditions.size(); ++i)
            {
                auto& c = node.EnterConditions[i];
                ImGui::PushID(static_cast<int>(i) + 1000);
                int typeIdx = 0;
                for (int k = 0; k < IM_ARRAYSIZE(kCondTypes); ++k)
                {
                    if (c.Type == kCondTypes[k]) { typeIdx = k; break; }
                }
                ImGui::SetNextItemWidth(150.0f);
                if (ImGui::Combo("##CType", &typeIdx, kCondTypes, IM_ARRAYSIZE(kCondTypes)))
                {
                    c.Type = kCondTypes[typeIdx];
                }
                ImGui::SameLine();
                ImGui::Checkbox("反転", &c.Invert);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(70.0f);
                ImGui::DragFloat("閾値", &c.Threshold, 0.05f, 0.0f, 100.0f, "%.2f");
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeCondIdx = static_cast<int>(i);
                ImGui::PopID();
            }
            if (removeCondIdx >= 0)
            {
                node.EnterConditions.erase(node.EnterConditions.begin() + removeCondIdx);
            }
            if (ImGui::SmallButton("+ 条件を追加"))
            {
                node.EnterConditions.push_back({ "DistanceLessThan", false, 3.0f, false, "" });
            }
        }

        // Tasks
        if (ImGui::CollapsingHeader("Tasks (並列実行タスク)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            static constexpr const char* kTaskTypes[] = {
                "Idle", "Patrol", "MoveToTarget", "Strafe", "RotateToTarget",
                "PlayMontageAndWait", "Wait", "Stagger", "Dead"
            };
            int removeTaskIdx = -1;
            for (std::size_t i = 0; i < node.Tasks.size(); ++i)
            {
                auto& t = node.Tasks[i];
                ImGui::PushID(static_cast<int>(i) + 2000);
                int typeIdx = 0;
                for (int k = 0; k < IM_ARRAYSIZE(kTaskTypes); ++k)
                {
                    if (t.Type == kTaskTypes[k]) { typeIdx = k; break; }
                }
                ImGui::SetNextItemWidth(155.0f);
                if (ImGui::Combo("##TType", &typeIdx, kTaskTypes, IM_ARRAYSIZE(kTaskTypes)))
                {
                    t.Type = kTaskTypes[typeIdx];
                }
                ImGui::SameLine();
                if (t.Type == "Wait")
                {
                    ImGui::SetNextItemWidth(75.0f);
                    ImGui::DragFloat("秒", &t.DurationSec, 0.05f, 0.05f, 10.0f, "%.2f");
                }
                else if (t.Type == "RotateToTarget")
                {
                    ImGui::SetNextItemWidth(75.0f);
                    ImGui::DragFloat("旋回", &t.TurnSpeed, 0.2f, 1.0f, 30.0f, "%.1f");
                }
                else
                {
                    ImGui::SetNextItemWidth(75.0f);
                    ImGui::DragFloat("速度倍率", &t.SpeedMultiplier, 0.05f, 0.1f, 3.0f, "%.2f");
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeTaskIdx = static_cast<int>(i);
                ImGui::PopID();
            }
            if (removeTaskIdx >= 0)
            {
                node.Tasks.erase(node.Tasks.begin() + removeTaskIdx);
            }
            if (ImGui::SmallButton("+ タスクを追加"))
            {
                node.Tasks.push_back({ "Wait", 1.0f, 0.0f, 0.5f, 8.0f, "" });
            }
        }

        // Transitions
        if (ImGui::CollapsingHeader("Transitions (遷移ルール)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            static constexpr const char* kTriggers[] = {
                "OnStateCompleted", "OnStateSucceeded", "OnStateFailed", "OnTick", "OnEvent"
            };
            int removeTrIdx = -1;
            for (std::size_t i = 0; i < node.Transitions.size(); ++i)
            {
                auto& tr = node.Transitions[i];
                ImGui::PushID(static_cast<int>(i) + 3000);
                int trigIdx = static_cast<int>(tr.Trigger);
                ImGui::SetNextItemWidth(135.0f);
                if (ImGui::Combo("##TrTrig", &trigIdx, kTriggers, IM_ARRAYSIZE(kTriggers)))
                {
                    tr.Trigger = static_cast<Engine::AI::EStateTreeTransitionTrigger>(trigIdx);
                }
                ImGui::SameLine();
                ImGui::Text("-> %s (P:%d)", tr.TargetStateId.c_str(), tr.Priority);
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeTrIdx = static_cast<int>(i);
                ImGui::PopID();
            }
            if (removeTrIdx >= 0)
            {
                node.Transitions.erase(node.Transitions.begin() + removeTrIdx);
            }
        }
    }
} // namespace Editor

#endif // WITH_EDITOR
