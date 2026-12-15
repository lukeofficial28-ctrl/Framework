#include "Editor/Panels/ActionStudioPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "System/Core/Logger.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace Editor
{
    void ActionStudioWindow::SelectCharacter(
        const std::string& characterId,
        Engine::Serialization::ActionLibrary& actionLibrary,
        TimelineWindow& timelineWindow)
    {
        m_selectedCharId = characterId;
        m_selectedActionIdx = -1;
        m_syncedToTimeline = false;

        if (const auto* set = actionLibrary.FindActionSet(characterId))
        {
            if (!set->Actions.empty())
            {
                SelectAction(0, actionLibrary, timelineWindow);
            }
        }
    }

    void ActionStudioWindow::SelectAction(
        Engine::i32 actionIndex,
        Engine::Serialization::ActionLibrary& actionLibrary,
        TimelineWindow& timelineWindow)
    {
        auto* set = actionLibrary.FindActionSetMutable(m_selectedCharId);
        if (!set || actionIndex < 0 || static_cast<std::size_t>(actionIndex) >= set->Actions.size())
        {
            m_selectedActionIdx = -1;
            m_syncedToTimeline = false;
            return;
        }
        m_selectedActionIdx = actionIndex;
        const auto& act = set->Actions[static_cast<std::size_t>(actionIndex)];
        timelineWindow.LoadActionTimeline(act.Timeline, set->CharacterId + "::" + act.DisplayName, set->CharacterId, actionIndex);
        m_syncedToTimeline = true;
    }

    void ActionStudioWindow::Draw(
        bool isPlayMode,
        Engine::Serialization::ActionLibrary& actionLibrary,
        TimelineWindow& timelineWindow,
        Engine::Rendering::MeshLibrary& meshLibrary,
        Engine::Scene::World& world,
        Engine::Scene::EntityId& inOutSelectedEntity)
    {
        if (!ImGui::Begin(WinId::ActionStudio))
        {
            ImGui::End();
            return;
        }

        const auto charIds = actionLibrary.GetCharacterIds();
        if (m_selectedCharId.empty() && !charIds.empty())
        {
            SelectCharacter(charIds.front(), actionLibrary, timelineWindow);
        }

        // Character Selector
        ImGui::SetNextItemWidth(170.0f);
        if (ImGui::BeginCombo("キャラクター", m_selectedCharId.empty() ? "(なし)" : m_selectedCharId.c_str()))
        {
            for (const auto& cid : charIds)
            {
                const bool sel = (cid == m_selectedCharId);
                if (ImGui::Selectable(cid.c_str(), sel))
                {
                    SelectCharacter(cid, actionLibrary, timelineWindow);
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("再読込"))
        {
            actionLibrary.Refresh();
            if (!m_selectedCharId.empty()) SelectCharacter(m_selectedCharId, actionLibrary, timelineWindow);
            m_statusMessage = "全アクションJSONを再読込しました。";
        }

        // Keep ActionStudio in sync with TimelineWindow's bound character/action (prevents cross-character overwrite!)
        if (!timelineWindow.GetBoundCharacterId().empty() &&
            timelineWindow.GetBoundCharacterId() != m_selectedCharId)
        {
            m_selectedCharId = timelineWindow.GetBoundCharacterId();
            m_selectedActionIdx = timelineWindow.GetBoundActionIndex();
            m_syncedToTimeline = (m_selectedActionIdx >= 0);
        }
        else if (!timelineWindow.GetBoundCharacterId().empty() &&
                 timelineWindow.GetBoundCharacterId() == m_selectedCharId &&
                 timelineWindow.GetBoundActionIndex() >= 0 &&
                 timelineWindow.GetBoundActionIndex() != m_selectedActionIdx)
        {
            m_selectedActionIdx = timelineWindow.GetBoundActionIndex();
            m_syncedToTimeline = true;
        }

        auto* set = actionLibrary.FindActionSetMutable(m_selectedCharId);
        if (!set)
        {
            ImGui::TextDisabled("Assets/Data/Actions/ にアクションセットがありません。");
            ImGui::End();
            return;
        }

        // Keep edited timeline synced ONLY into the exact matching bound ActionAsset
        if (m_syncedToTimeline &&
            m_selectedActionIdx >= 0 &&
            timelineWindow.GetBoundCharacterId() == m_selectedCharId &&
            timelineWindow.GetBoundActionIndex() == m_selectedActionIdx &&
            static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
        {
            auto& activeAct = set->Actions[static_cast<std::size_t>(m_selectedActionIdx)];
            activeAct.Timeline = timelineWindow.GetTimeline();
            activeAct.ClipName = activeAct.Timeline.ClipName;
        }

        // Quick 1-click actions: Spawn/Select Model & Launch Test Lab
        if (!isPlayMode)
        {
            if (ImGui::Button("モデル読込＆選択"))
            {
                const std::string entName = (set->CharacterId == "Player")
                    ? "PlayerCharacter"
                    : ("StudioPreview_" + set->CharacterId);
                auto* ent = world.FindEntityByName(entName);
                if (!ent)
                {
                    const auto id = world.CreateEntity(entName);
                    ent = world.FindEntity(id);
                    if (ent)
                    {
                        ent->Transform.Position = { 0.0f, 0.0f, 2.5f };
                        ent->Transform.RotationEuler = { 0.0f, 3.14159f, 0.0f };
                        ent->Transform.Dirty = true;
                        ent->Combat.Enabled = true;
                        ent->Combat.Team = (set->CharacterId == "Player")
                            ? Engine::Scene::CombatTeam::Player
                            : Engine::Scene::CombatTeam::Enemy;
                    }
                }
                if (ent)
                {
                    ent->MeshRenderer.Enabled = true;
                    ent->MeshRenderer.MeshAssetPath = set->ModelAssetPath;
                    ent->Animator.Enabled = true;
                    if (m_selectedActionIdx >= 0 && static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
                    {
                        ent->Animator.ActiveClipName = set->Actions[static_cast<std::size_t>(m_selectedActionIdx)].ClipName;
                    }
                    inOutSelectedEntity = ent->Id;
                    world.UpdateTransforms();
                    m_statusMessage = "モデルを配置しました: " + set->ModelAssetPath;
                }
            }
            ImGui::SameLine();
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.30f, 1.0f));
        if (ImGui::Button("▶ 実験室でテスト") && m_launchTestLabCb)
        {
            actionLibrary.SaveActionSet(*set);
            m_launchTestLabCb(set->CharacterId);
        }
        ImGui::PopStyleColor();

        ImGui::TextDisabled("モデル: %s", set->ModelAssetPath.c_str());

        if (!m_statusMessage.empty())
        {
            ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.55f, 1.0f), "%s", m_statusMessage.c_str());
        }

        ImGui::Separator();

        // Action List & Create / Duplicate / Delete
        const Engine::Rendering::GPUMesh* charMesh = meshLibrary.GetOrLoad(set->ModelAssetPath);

        if (ImGui::SmallButton("+ 新規アクション"))
        {
            Engine::Animation::ActionAsset fresh{};
            const std::size_t idx = set->Actions.size() + 1;
            fresh.Id = "CustomAction_" + std::to_string(idx);
            fresh.DisplayName = set->CharacterId + " Attack #" + std::to_string(idx);
            if (charMesh && !charMesh->GetAnimations().empty())
            {
                fresh.ClipName = charMesh->GetAnimations().front().Name;
                fresh.Timeline.TotalFrames = std::max<Engine::i32>(10, charMesh->GetAnimations().front().TotalFrames);
            }
            else
            {
                fresh.ClipName = "Attack_1";
                fresh.Timeline.TotalFrames = 60;
            }
            fresh.Timeline.ClipName = fresh.ClipName;
            fresh.Timeline.FrameRate = 60;
            fresh.Timeline.Phases = { 16, 36, 12, 24, 3.0f, 44, fresh.Timeline.TotalFrames, 0, 0 };

            Engine::Animation::AnimationNotifyEvent hb{};
            hb.Name = "MainHitBox";
            hb.Type = Engine::Animation::NotifyTrackType::HitBox;
            hb.StartFrame = 18;
            hb.EndFrame = 34;
            hb.HitBox.AttachToBone = false;
            hb.HitBox.Shape = Engine::Animation::HitBoxShape::Fan;
            hb.HitBox.LocalOffset = { 0.0f, 0.9f, 0.3f };
            hb.HitBox.Radius = 2.5f;
            hb.HitBox.FanAngleDegrees = 120.0f;
            fresh.Timeline.Events.push_back(std::move(hb));

            set->Actions.push_back(std::move(fresh));
            SelectAction(static_cast<Engine::i32>(set->Actions.size()) - 1, actionLibrary, timelineWindow);
            m_statusMessage = "新規アクションを作成しました。";
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("複製") && m_selectedActionIdx >= 0 &&
            static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
        {
            auto copy = set->Actions[static_cast<std::size_t>(m_selectedActionIdx)];
            copy.Id += "_Copy";
            copy.DisplayName += " (コピー)";
            set->Actions.push_back(std::move(copy));
            SelectAction(static_cast<Engine::i32>(set->Actions.size()) - 1, actionLibrary, timelineWindow);
            m_statusMessage = "アクションを複製しました。";
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("削除") && set->Actions.size() > 1 && m_selectedActionIdx >= 0 &&
            static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
        {
            set->Actions.erase(set->Actions.begin() + m_selectedActionIdx);
            SelectAction(0, actionLibrary, timelineWindow);
            m_statusMessage = "アクションを削除しました。";
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.48f, 0.78f, 1.0f));
        if (ImGui::SmallButton("JSON保存"))
        {
            if (actionLibrary.SaveActionSet(*set))
            {
                m_statusMessage = "保存完了: " + set->CharacterId + ".actions.json";
            }
        }
        ImGui::PopStyleColor();

        // Action selector dropdown
        const char* curActLabel = (m_selectedActionIdx >= 0 && static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
            ? set->Actions[static_cast<std::size_t>(m_selectedActionIdx)].DisplayName.c_str()
            : "(アクション選択)";
        if (ImGui::BeginCombo("編集アクション", curActLabel))
        {
            for (Engine::i32 i = 0; i < static_cast<Engine::i32>(set->Actions.size()); ++i)
            {
                const bool sel = (i == m_selectedActionIdx);
                if (ImGui::Selectable(set->Actions[static_cast<std::size_t>(i)].DisplayName.c_str(), sel))
                {
                    SelectAction(i, actionLibrary, timelineWindow);
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        if (m_selectedActionIdx >= 0 && static_cast<std::size_t>(m_selectedActionIdx) < set->Actions.size())
        {
            auto& act = set->Actions[static_cast<std::size_t>(m_selectedActionIdx)];
            auto& tl = timelineWindow.GetTimeline();

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.46f, 0.76f, 1.0f));
            if (ImGui::Button("▶ 0Fからプレビュー再生", ImVec2(-1.0f, 0.0f)))
            {
                timelineWindow.PlayFromStart();
            }
            ImGui::PopStyleColor();

            char nameBuf[128]{};
            std::snprintf(nameBuf, sizeof(nameBuf), "%s", act.DisplayName.c_str());
            if (ImGui::InputText("表示名", nameBuf, sizeof(nameBuf)))
            {
                act.DisplayName = nameBuf;
            }

            // Animation clip picker from real loaded .gltf/.glb model
            if (charMesh && !charMesh->GetAnimations().empty())
            {
                if (ImGui::BeginCombo("モーションクリップ", tl.ClipName.c_str()))
                {
                    for (const auto& clip : charMesh->GetAnimations())
                    {
                        const bool sel = (clip.Name == tl.ClipName);
                        if (ImGui::Selectable(clip.Name.c_str(), sel))
                        {
                            tl.ClipName = clip.Name;
                            tl.TotalFrames = std::max<Engine::i32>(10, clip.TotalFrames);
                            act.ClipName = clip.Name;
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
            }
            ImGui::SliderFloat("再生速度", &act.PlaybackSpeed, 0.2f, 2.5f);
            ImGui::DragInt("総フレーム数", &tl.TotalFrames, 1.0f, 10, 300);

            ImGui::Separator();
            if (ImGui::CollapsingHeader("フェーズ区間設定 (タイムラインと連動)", ImGuiTreeNodeFlags_DefaultOpen))
            {
                auto& ph = tl.Phases;
                ImGui::SliderInt("[黄] 予備動作(溜め)終了F", &ph.WindupEndFrame, 0, tl.TotalFrames);
                ImGui::SliderInt("[橙] 攻撃判定フェーズ終了F", &ph.ActiveEndFrame, ph.WindupEndFrame, tl.TotalFrames);
                ImGui::DragIntRange2("[緑] 踏み込み区間 (F)", &ph.StepStartFrame, &ph.StepEndFrame, 0.25f, 0, tl.TotalFrames);
                ImGui::SliderFloat("[緑] 踏み込み速度 (m/s)", &ph.StepSpeed, 0.0f, 18.0f);
                ImGui::DragIntRange2("[水] キャンセル猶予 (F)", &ph.CancelStartFrame, &ph.CancelEndFrame, 0.25f, 0, tl.TotalFrames);
                ImGui::DragIntRange2("[紫] 無敵・回避フレーム", &ph.InvincibleStartFrame, &ph.InvincibleEndFrame, 0.25f, 0, tl.TotalFrames);
            }
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
