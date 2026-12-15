#include "Editor/Panels/ActionTimelinePanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "Engine/Animation/AnimationNotifySystem.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/Logger.h"
#include "Engine/Data/TimelineSerializer.h"

#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Editor
{
    void TimelineWindow::Initialize(
        const std::filesystem::path& timelinesDirectory,
        const std::filesystem::path& defaultTimelinePath)
    {
        m_timelinesDir = timelinesDirectory;
        m_timelinePath = defaultTimelinePath;
        if (!std::filesystem::exists(m_timelinePath) ||
            !Engine::Serialization::TimelineSerializer::LoadTimeline(m_timelinePath, m_timeline))
        {
            m_timeline = Engine::Animation::ProceduralAnimationLibrary::CreateDefaultSlashTimeline();
            Engine::Serialization::TimelineSerializer::SaveTimeline(m_timelinePath, m_timeline);
        }
        m_currentFrame = 0.0f;
        m_playing = false;
        m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
    }

    std::filesystem::path TimelineWindow::BuildTimelinePathForClip(const std::string& clipName) const
    {
        std::string safe;
        safe.reserve(clipName.size());
        for (unsigned char c : clipName)
        {
            if (std::isalnum(c))
            {
                safe.push_back(static_cast<char>(std::tolower(c)));
            }
            else
            {
                safe.push_back('_');
            }
        }
        if (safe.empty())
        {
            safe = "unnamed_clip";
        }
        return m_timelinesDir / ("tl_" + safe + ".json");
    }

    namespace
    {
        Engine::Animation::CharacterActionSet* ResolveActionSetForEntity(
            const Engine::Scene::EntityRecord* entity,
            Engine::Serialization::ActionLibrary& actionLibrary)
        {
            if (!entity)
            {
                return nullptr;
            }
            if (!entity->EnemyAI.ActionSetId.empty())
            {
                if (auto* s = actionLibrary.FindActionSetMutable(entity->EnemyAI.ActionSetId))
                {
                    return s;
                }
            }
            if (entity->Name.rfind("LabEnemy_", 0) == 0)
            {
                if (auto* s = actionLibrary.FindActionSetMutable(entity->Name.substr(9)))
                {
                    return s;
                }
            }
            if (entity->Name.rfind("StudioPreview_", 0) == 0)
            {
                if (auto* s = actionLibrary.FindActionSetMutable(entity->Name.substr(14)))
                {
                    return s;
                }
            }
            if (entity->Name == "PlayerCharacter")
            {
                if (!entity->MeshRenderer.MeshAssetPath.empty())
                {
                    if (auto* s = actionLibrary.FindActionSetByModelPathMutable(entity->MeshRenderer.MeshAssetPath))
                    {
                        return s;
                    }
                }
                if (auto* s = actionLibrary.FindActionSetMutable("Player"))
                {
                    return s;
                }
            }
            if (!entity->MeshRenderer.MeshAssetPath.empty())
            {
                if (auto* s = actionLibrary.FindActionSetByModelPathMutable(entity->MeshRenderer.MeshAssetPath))
                {
                    return s;
                }
            }
            return nullptr;
        }
    } // namespace

    void TimelineWindow::SyncToBoundAction(Engine::Serialization::ActionLibrary& actionLibrary)
    {
        if (m_boundCharacterId.empty() || m_boundActionIndex < 0)
        {
            return;
        }
        if (auto* set = actionLibrary.FindActionSetMutable(m_boundCharacterId))
        {
            const std::size_t idx = static_cast<std::size_t>(m_boundActionIndex);
            if (idx < set->Actions.size())
            {
                set->Actions[idx].Timeline = m_timeline;
                set->Actions[idx].ClipName = m_timeline.ClipName;
            }
        }
    }

    bool TimelineWindow::SaveBoundActionSet(Engine::Serialization::ActionLibrary& actionLibrary)
    {
        SyncToBoundAction(actionLibrary);
        if (!m_boundCharacterId.empty())
        {
            if (auto* set = actionLibrary.FindActionSetMutable(m_boundCharacterId))
            {
                if (actionLibrary.SaveActionSet(*set))
                {
                    m_saveStatusMessage = "保存完了: " + set->CharacterId + ".actions.json [" + m_timeline.ClipName + "]";
                    m_saveStatusTimer = 4.0f;
                    return true;
                }
            }
        }
        if (!m_timelinePath.empty())
        {
            if (Engine::Serialization::TimelineSerializer::SaveTimeline(m_timelinePath, m_timeline))
            {
                m_saveStatusMessage = "保存完了: " + m_timelinePath.filename().string();
                m_saveStatusTimer = 4.0f;
                return true;
            }
        }
        return false;
    }

    void TimelineWindow::SwitchToClip(
        const Engine::Animation::AnimationClip& clip,
        Engine::Serialization::ActionLibrary* actionLibrary,
        Engine::Animation::CharacterActionSet* boundSet)
    {
        // Save any edits on the previously active action into ActionLibrary before switching clips!
        if (actionLibrary)
        {
            SyncToBoundAction(*actionLibrary);
        }

        m_currentFrame = 0.0f;
        m_playing = false;
        m_previewNotifySystem.ResetState();
        m_prevEditFrame = -1.0f;

        // Primary path: bind directly to THIS character's <CharacterId>.actions.json entry!
        if (boundSet)
        {
            m_boundCharacterId = boundSet->CharacterId;
            Engine::i32 matchIdx = -1;
            for (std::size_t i = 0; i < boundSet->Actions.size(); ++i)
            {
                if (boundSet->Actions[i].ClipName == clip.Name)
                {
                    matchIdx = static_cast<Engine::i32>(i);
                    break;
                }
            }

            if (matchIdx < 0)
            {
                // Auto-create a clean per-character ActionAsset entry inside <CharacterId>.actions.json
                Engine::Animation::ActionAsset fresh{};
                fresh.Id = boundSet->CharacterId + "_" + clip.Name;
                fresh.DisplayName = boundSet->CharacterId + " " + clip.Name;
                fresh.ClipName = clip.Name;
                fresh.Timeline.ClipName = clip.Name;
                fresh.Timeline.FrameRate = std::max<Engine::i32>(1, static_cast<Engine::i32>(std::round(clip.FrameRate)));
                fresh.Timeline.TotalFrames = std::max<Engine::i32>(1, clip.TotalFrames);
                boundSet->Actions.push_back(std::move(fresh));
                matchIdx = static_cast<Engine::i32>(boundSet->Actions.size()) - 1;
            }

            m_boundActionIndex = matchIdx;
            auto& act = boundSet->Actions[static_cast<std::size_t>(matchIdx)];
            m_timeline = act.Timeline;
            m_timeline.ClipName = clip.Name;
            if (m_timeline.TotalFrames <= 0)
            {
                m_timeline.TotalFrames = std::max<Engine::i32>(1, clip.TotalFrames);
            }
            m_activeActionLabel = boundSet->CharacterId + "::" + act.DisplayName;
            m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
            ENGINE_LOG_INFO("TimelineEditor", "Switched to ActionLibrary clip: " + boundSet->CharacterId + ".actions.json [" + clip.Name + "]");
            return;
        }

        // Legacy fallback only when editing a standalone non-ActionLibrary mesh
        const std::filesystem::path clipPath = BuildTimelinePathForClip(clip.Name);
        m_timelinePath = clipPath;
        m_boundCharacterId.clear();
        m_boundActionIndex = -1;

        Engine::Animation::AnimationClipTimeline loaded{};
        if (std::filesystem::exists(clipPath) &&
            Engine::Serialization::TimelineSerializer::LoadTimeline(clipPath, loaded))
        {
            m_timeline = std::move(loaded);
            m_timeline.ClipName = clip.Name;
            if (m_timeline.TotalFrames <= 0)
            {
                m_timeline.TotalFrames = std::max<Engine::i32>(1, clip.TotalFrames);
            }
        }
        else
        {
            m_timeline = {};
            m_timeline.ClipName = clip.Name;
            m_timeline.FrameRate = std::max<Engine::i32>(1, static_cast<Engine::i32>(std::round(clip.FrameRate)));
            m_timeline.TotalFrames = std::max<Engine::i32>(1, clip.TotalFrames);
        }
        m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
        ENGINE_LOG_INFO("TimelineEditor", "Switched active timeline clip to: " + clip.Name);
    }

    void TimelineWindow::LoadActionTimeline(
        const Engine::Animation::AnimationClipTimeline& timeline,
        const std::string& labelOverride,
        const std::string& boundCharacterId,
        Engine::i32 boundActionIndex)
    {
        m_timeline = timeline;
        m_activeActionLabel = labelOverride;
        if (!boundCharacterId.empty())
        {
            m_boundCharacterId = boundCharacterId;
            m_boundActionIndex = boundActionIndex;
        }
        m_currentFrame = 0.0f;
        m_playing = false;
        m_previewNotifySystem.ResetState();
        m_prevEditFrame = -1.0f;
        m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
    }

    void TimelineWindow::DrawPhaseTimelineBar(bool isPlayMode)
    {
        auto& ph = m_timeline.Phases;
        const Engine::i32 total = std::max<Engine::i32>(m_timeline.TotalFrames, 1);
        const float totalF = static_cast<float>(total);

        ph.WindupEndFrame = std::clamp(ph.WindupEndFrame, 0, total);
        ph.ActiveEndFrame = std::clamp(ph.ActiveEndFrame, ph.WindupEndFrame, total);
        ph.StepStartFrame = std::clamp(ph.StepStartFrame, 0, total);
        ph.StepEndFrame = std::clamp(ph.StepEndFrame, ph.StepStartFrame, total);
        ph.CancelStartFrame = std::clamp(ph.CancelStartFrame, 0, total);
        ph.CancelEndFrame = std::clamp(ph.CancelEndFrame, ph.CancelStartFrame, total);
        ph.InvincibleStartFrame = std::clamp(ph.InvincibleStartFrame, 0, total);
        ph.InvincibleEndFrame = std::clamp(ph.InvincibleEndFrame, ph.InvincibleStartFrame, total);

        const float barW = std::max(80.0f, ImGui::GetContentRegionAvail().x);
        const float rulerH = 14.0f;
        const float row1H = 22.0f;
        const float row2H = 14.0f;
        const float totalH = rulerH + row1H + row2H + 6.0f;

        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 r1Min(origin.x, origin.y + rulerH);
        const ImVec2 r1Max(origin.x + barW, r1Min.y + row1H);
        const ImVec2 r2Min(origin.x, r1Max.y + 3.0f);
        const ImVec2 r2Max(origin.x + barW, r2Min.y + row2H);

        auto fToX = [&](float f) -> float { return origin.x + (std::clamp(f, 0.0f, totalF) / totalF) * barW; };
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Ruler ticks every 10 frames
        for (int f = 0; f <= total; f += 10)
        {
            const float tx = fToX(static_cast<float>(f));
            dl->AddLine(ImVec2(tx, origin.y + rulerH - 4.0f), ImVec2(tx, r2Max.y), IM_COL32(85, 92, 110, 110), 1.0f);
            char buf[16]{};
            std::snprintf(buf, sizeof(buf), "%dF", f);
            if (tx + 22.0f <= origin.x + barW + 4.0f)
            {
                dl->AddText(ImVec2(tx + 2.0f, origin.y - 1.0f), IM_COL32(155, 168, 190, 220), buf);
            }
        }

        // Row 1: Yellow (Windup) -> Orange (Active) -> Blue (Recovery)
        const float xWindup = fToX(static_cast<float>(ph.WindupEndFrame));
        const float xActive = fToX(static_cast<float>(ph.ActiveEndFrame));

        dl->AddRectFilled(r1Min, r1Max, IM_COL32(28, 32, 42, 255), 3.0f);
        if (xWindup > r1Min.x + 1.0f)
        {
            dl->AddRectFilled(r1Min, ImVec2(xWindup, r1Max.y), IM_COL32(224, 172, 42, 220), 3.0f);
            if (xWindup - r1Min.x > 46.0f)
                dl->AddText(ImVec2(r1Min.x + 5.0f, r1Min.y + 3.0f), IM_COL32(20, 16, 10, 240), "溜め");
        }
        if (xActive > xWindup + 1.0f)
        {
            dl->AddRectFilled(ImVec2(xWindup, r1Min.y), ImVec2(xActive, r1Max.y), IM_COL32(215, 96, 36, 215), 2.0f);
            if (xActive - xWindup > 42.0f)
                dl->AddText(ImVec2(xWindup + 5.0f, r1Min.y + 3.0f), IM_COL32(255, 245, 232, 240), "攻撃");
        }
        if (r1Max.x > xActive + 1.0f)
        {
            dl->AddRectFilled(ImVec2(xActive, r1Min.y), r1Max, IM_COL32(52, 126, 218, 215), 3.0f);
            if (r1Max.x - xActive > 46.0f)
                dl->AddText(ImVec2(xActive + 5.0f, r1Min.y + 3.0f), IM_COL32(236, 246, 255, 240), "硬直");
        }
        // Draggable phase divider handles
        dl->AddRectFilled(ImVec2(xWindup - 2.0f, r1Min.y), ImVec2(xWindup + 2.0f, r1Max.y), IM_COL32(255, 245, 170, 245));
        dl->AddRectFilled(ImVec2(xActive - 2.0f, r1Min.y), ImVec2(xActive + 2.0f, r1Max.y), IM_COL32(180, 230, 255, 245));

        // Row 2: Green (Step) + Cyan (Cancel Window) + Purple (Invincible)
        dl->AddRectFilled(r2Min, r2Max, IM_COL32(22, 26, 34, 255), 3.0f);
        if (ph.StepEndFrame > ph.StepStartFrame)
        {
            dl->AddRectFilled(
                ImVec2(fToX(static_cast<float>(ph.StepStartFrame)), r2Min.y + 1.0f),
                ImVec2(fToX(static_cast<float>(ph.StepEndFrame)), r2Min.y + 6.0f),
                IM_COL32(72, 215, 122, 220), 2.0f);
        }
        if (ph.CancelEndFrame > ph.CancelStartFrame)
        {
            dl->AddRectFilled(
                ImVec2(fToX(static_cast<float>(ph.CancelStartFrame)), r2Min.y + 7.0f),
                ImVec2(fToX(static_cast<float>(ph.CancelEndFrame)), r2Max.y - 1.0f),
                IM_COL32(62, 208, 245, 220), 2.0f);
        }
        if (ph.InvincibleEndFrame > ph.InvincibleStartFrame)
        {
            dl->AddRectFilled(
                ImVec2(fToX(static_cast<float>(ph.InvincibleStartFrame)), r2Min.y + 2.0f),
                ImVec2(fToX(static_cast<float>(ph.InvincibleEndFrame)), r2Max.y - 2.0f),
                IM_COL32(190, 95, 255, 210), 2.0f);
        }

        // Playhead line
        const float playX = fToX(m_currentFrame);
        dl->AddLine(ImVec2(playX, r1Min.y), ImVec2(playX, r2Max.y), IM_COL32(255, 228, 65, 255), 2.0f);
        dl->AddRect(r1Min, r1Max, IM_COL32(105, 125, 160, 200), 3.0f);
        dl->AddRect(r2Min, r2Max, IM_COL32(95, 110, 140, 180), 3.0f);

        // Interactive dragging of WindupEnd / ActiveEnd dividers + scrubbing
        ImGui::InvisibleButton("##PhaseBarCanvas", ImVec2(barW, totalH));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool inRow1 = (mouse.y >= r1Min.y - 2.0f && mouse.y <= r1Max.y + 2.0f);

        if (hovered && !isPlayMode && m_phaseDragMode == 0 && inRow1)
        {
            if (std::abs(mouse.x - xWindup) <= 7.0f || std::abs(mouse.x - xActive) <= 7.0f)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
        }
        if (ImGui::IsItemActivated() && !isPlayMode)
        {
            if (inRow1 && std::abs(mouse.x - xWindup) <= 7.0f)      m_phaseDragMode = 1;
            else if (inRow1 && std::abs(mouse.x - xActive) <= 7.0f) m_phaseDragMode = 2;
            else
            {
                m_currentFrame = std::clamp((mouse.x - origin.x) / barW, 0.0f, 1.0f) * totalF;
                m_playing = false;
            }
        }
        if (m_phaseDragMode != 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const Engine::i32 f = static_cast<Engine::i32>(std::round(std::clamp((mouse.x - origin.x) / barW, 0.0f, 1.0f) * totalF));
            if (m_phaseDragMode == 1) ph.WindupEndFrame = std::clamp(f, 0, ph.ActiveEndFrame);
            if (m_phaseDragMode == 2) ph.ActiveEndFrame = std::clamp(f, ph.WindupEndFrame, total);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_phaseDragMode = 0;
        }
    }

    void TimelineWindow::DrawAndSync(
        float deltaTimeSec,
        bool isPlayMode,
        bool drawWindow,
        Engine::Scene::EntityId selectedEntityId,
        Engine::Scene::World& world,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Rendering::MeshLibrary& meshLibrary,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Rendering::DebugPass& DebugPass,
        Engine::Audio::AudioManager& audioManager)
    {
        if (m_saveStatusTimer > 0.0f)
        {
            m_saveStatusTimer = std::max(0.0f, m_saveStatusTimer - deltaTimeSec);
        }

        // Prefer selected skeletal entity (works in BOTH Edit Mode and Play Mode so Enemy Lab tracks the active enemy!)
        Engine::Scene::EntityRecord* targetEntity = nullptr;
        if (selectedEntityId.IsValid())
        {
            if (auto* sel = world.FindEntity(selectedEntityId))
            {
                if (sel->Active && sel->MeshRenderer.Enabled)
                {
                    if (const auto* selMesh = meshLibrary.GetOrLoad(sel->MeshRenderer.MeshAssetPath))
                    {
                        if (selMesh->GetSkeleton().HasBones())
                        {
                            targetEntity = sel;
                        }
                    }
                }
            }
        }
        if (!targetEntity)
        {
            targetEntity = world.FindEntityByName("PlayerCharacter");
        }

        const Engine::Rendering::GPUMesh* targetMesh = (targetEntity && targetEntity->MeshRenderer.Enabled)
            ? meshLibrary.GetOrLoad(targetEntity->MeshRenderer.MeshAssetPath)
            : nullptr;

        // Auto-bind TimelineWindow to the selected character's REAL ActionLibrary JSON (<CharId>.actions.json)!
        Engine::Animation::CharacterActionSet* boundSet = ResolveActionSetForEntity(targetEntity, actionLibrary);
        if (!isPlayMode && targetEntity && boundSet)
        {
            const bool entitySwitched = (targetEntity->Id != m_lastTargetEntityId) || (m_boundCharacterId != boundSet->CharacterId);
            if (entitySwitched)
            {
                SyncToBoundAction(actionLibrary);
                m_lastTargetEntityId = targetEntity->Id;
                m_boundCharacterId = boundSet->CharacterId;
                m_boundActionIndex = -1;

                if (!boundSet->Actions.empty())
                {
                    Engine::i32 pickIdx = 0;
                    if (!targetEntity->Animator.ActiveClipName.empty())
                    {
                        for (std::size_t i = 0; i < boundSet->Actions.size(); ++i)
                        {
                            if (boundSet->Actions[i].ClipName == targetEntity->Animator.ActiveClipName)
                            {
                                pickIdx = static_cast<Engine::i32>(i);
                                break;
                            }
                        }
                    }
                    m_boundActionIndex = pickIdx;
                    const auto& act = boundSet->Actions[static_cast<std::size_t>(pickIdx)];
                    m_timeline = act.Timeline;
                    if (m_timeline.ClipName.empty())
                    {
                        m_timeline.ClipName = act.ClipName;
                    }
                    m_activeActionLabel = boundSet->CharacterId + "::" + act.DisplayName;
                    m_currentFrame = 0.0f;
                    m_playing = false;
                    m_previewNotifySystem.ResetState();
                    m_prevEditFrame = -1.0f;
                    m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
                    ENGINE_LOG_INFO("TimelineEditor", "Auto-bound to " + boundSet->CharacterId + ".actions.json [" + m_timeline.ClipName + "]");
                }
            }
        }

        if (isPlayMode && targetEntity)
        {
            m_currentFrame = targetEntity->Animator.GetCurrentFrame(static_cast<float>(m_timeline.FrameRate));
            m_playing = targetEntity->Animator.IsPlaying;
        }

        if (drawWindow)
        {
            if (ImGui::Begin(WinId::Timeline))
            {
                if (isPlayMode)
                {
                    ImGui::BeginDisabled();
                }

                if (ImGui::Button(m_playing ? "一時停止" : "再生"))
                {
                    m_playing = !m_playing;
                }
                ImGui::SameLine();
                if (ImGui::Button("|<"))
                {
                    m_playing = false;
                    m_currentFrame = 0.0f;
                }
                ImGui::SameLine();
                if (ImGui::Button("< -1F"))
                {
                    m_playing = false;
                    m_currentFrame = std::max(0.0f, std::floor(m_currentFrame) - 1.0f);
                }
                ImGui::SameLine();
                if (ImGui::Button("+1F >"))
                {
                    m_playing = false;
                    m_currentFrame = std::min(static_cast<float>(m_timeline.TotalFrames), std::floor(m_currentFrame) + 1.0f);
                }
                ImGui::SameLine();
                ImGui::Checkbox("ループ", &m_looping);

                // Animation Clip Selector Dropdown (supports both procedural and imported external .glb clips!)
                ImGui::SameLine();
                ImGui::SetNextItemWidth(175.0f);
                if (ImGui::BeginCombo("##ClipSelect", m_timeline.ClipName.c_str()))
                {
                    if (targetMesh && !targetMesh->GetAnimations().empty())
                    {
                        for (const auto& clip : targetMesh->GetAnimations())
                        {
                            const bool isSel = (clip.Name == m_timeline.ClipName);
                            if (ImGui::Selectable(clip.Name.c_str(), isSel))
                            {
                                SwitchToClip(clip, &actionLibrary, boundSet);
                            }
                            if (isSel)
                            {
                                ImGui::SetItemDefaultFocus();
                            }
                        }
                    }
                    else
                    {
                        ImGui::TextDisabled("モーションがありません");
                    }
                    ImGui::EndCombo();
                }

                if (isPlayMode)
                {
                    ImGui::EndDisabled();
                }

                ImGui::SameLine();
                const char* liveClip = (isPlayMode && targetEntity && !targetEntity->Animator.ActiveClipName.empty())
                    ? targetEntity->Animator.ActiveClipName.c_str()
                    : m_timeline.ClipName.c_str();
                ImGui::Text("| 対象: %s [%s] | %.1f / %d F",
                    targetEntity ? targetEntity->Name.c_str() : "なし",
                    liveClip,
                    m_currentFrame, m_timeline.TotalFrames);

                ImGui::SameLine();
                const std::string saveLabel = !m_boundCharacterId.empty()
                    ? ("保存 (" + m_boundCharacterId + ".actions.json)")
                    : "保存";
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.50f, 0.80f, 1.0f));
                if (ImGui::Button(saveLabel.c_str()))
                {
                    SaveBoundActionSet(actionLibrary);
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
                if (ImGui::Button("読込"))
                {
                    if (!m_boundCharacterId.empty())
                    {
                        actionLibrary.Refresh();
                        if (auto* reloaded = actionLibrary.FindActionSetMutable(m_boundCharacterId))
                        {
                            if (m_boundActionIndex >= 0 && static_cast<std::size_t>(m_boundActionIndex) < reloaded->Actions.size())
                            {
                                m_timeline = reloaded->Actions[static_cast<std::size_t>(m_boundActionIndex)].Timeline;
                                m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
                                m_saveStatusMessage = "再読込: " + m_boundCharacterId + ".actions.json";
                                m_saveStatusTimer = 3.0f;
                            }
                        }
                    }
                    else if (Engine::Serialization::TimelineSerializer::LoadTimeline(m_timelinePath, m_timeline))
                    {
                        m_selectedEvent = m_timeline.Events.empty() ? -1 : 0;
                    }
                }
                if (m_saveStatusTimer > 0.0f && !m_saveStatusMessage.empty())
                {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.35f, 0.96f, 0.55f, 1.0f), "%s", m_saveStatusMessage.c_str());
                }

                if (ImGui::SmallButton("+ 攻撃判定"))
                {
                    Engine::Animation::AnimationNotifyEvent ev{};
                    ev.Name = "HitBox_" + std::to_string(m_timeline.Events.size());
                    ev.Type = Engine::Animation::NotifyTrackType::HitBox;
                    ev.StartFrame = static_cast<Engine::i32>(std::clamp(m_currentFrame, 0.0f, static_cast<float>(std::max(0, m_timeline.TotalFrames - 10))));
                    ev.EndFrame = std::min(m_timeline.TotalFrames, ev.StartFrame + 12);
                    if (targetMesh && targetMesh->GetSkeleton().HasBones())
                    {
                        if (targetMesh->GetSkeleton().FindBoneIndex("RightHand") < 0)
                        {
                            ev.HitBox.BoneName = targetMesh->GetSkeleton().Bones.back().Name;
                        }
                    }
                    m_timeline.Events.push_back(std::move(ev));
                    m_selectedEvent = static_cast<Engine::i32>(m_timeline.Events.size()) - 1;
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("+ VFX"))
                {
                    Engine::Animation::AnimationNotifyEvent ev{};
                    ev.Name = "VFX_" + std::to_string(m_timeline.Events.size());
                    ev.Type = Engine::Animation::NotifyTrackType::VFX;
                    ev.StartFrame = static_cast<Engine::i32>(std::clamp(m_currentFrame, 0.0f, static_cast<float>(std::max(0, m_timeline.TotalFrames - 8))));
                    ev.EndFrame = std::min(m_timeline.TotalFrames, ev.StartFrame + 10);
                    m_timeline.Events.push_back(std::move(ev));
                    m_selectedEvent = static_cast<Engine::i32>(m_timeline.Events.size()) - 1;
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("+ 効果音"))
                {
                    Engine::Animation::AnimationNotifyEvent ev{};
                    ev.Name = "Audio_" + std::to_string(m_timeline.Events.size());
                    ev.Type = Engine::Animation::NotifyTrackType::Audio;
                    ev.StartFrame = static_cast<Engine::i32>(std::clamp(m_currentFrame, 0.0f, static_cast<float>(std::max(0, m_timeline.TotalFrames - 5))));
                    ev.EndFrame = std::min(m_timeline.TotalFrames, ev.StartFrame + 6);
                    m_timeline.Events.push_back(std::move(ev));
                    m_selectedEvent = static_cast<Engine::i32>(m_timeline.Events.size()) - 1;
                }
                if (HasSelectedEvent())
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("イベント削除"))
                    {
                        m_timeline.Events.erase(m_timeline.Events.begin() + m_selectedEvent);
                        if (m_selectedEvent >= static_cast<Engine::i32>(m_timeline.Events.size()))
                        {
                            m_selectedEvent = static_cast<Engine::i32>(m_timeline.Events.size()) - 1;
                        }
                    }
                }

                if (!isPlayMode)
                {
                    if (m_playing)
                    {
                        m_currentFrame += deltaTimeSec * static_cast<float>(m_timeline.FrameRate);
                        if (m_currentFrame >= static_cast<float>(m_timeline.TotalFrames))
                        {
                            if (m_looping)
                            {
                                m_currentFrame = std::fmod(m_currentFrame, static_cast<float>(std::max(m_timeline.TotalFrames, 1)));
                            }
                            else
                            {
                                m_currentFrame = static_cast<float>(m_timeline.TotalFrames);
                                m_playing = false;
                            }
                        }
                    }

                    ImGui::SetNextItemWidth(-1.0f);
                    if (ImGui::SliderFloat("##FrameSeek", &m_currentFrame, 0.0f, static_cast<float>(m_timeline.TotalFrames), "%.1f F"))
                    {
                        m_playing = false;
                    }
                }
                else
                {
                    ImGui::ProgressBar(
                        m_currentFrame / static_cast<float>(std::max(m_timeline.TotalFrames, 1)),
                        ImVec2(-1.0f, 0.0f),
                        "プレイ中 (リアルタイム同期)");
                }

                ImGui::Separator();

                const auto& phSummary = m_timeline.Phases;
                ImGui::TextDisabled(
                    "フェーズ: [黄]溜め 0-%dF | [橙]攻撃 %d-%dF | [青]硬直 %d-%dF | [緑]踏み込み %d-%dF | [水]キャンセル %d-%dF",
                    phSummary.WindupEndFrame, phSummary.WindupEndFrame, phSummary.ActiveEndFrame,
                    phSummary.ActiveEndFrame, m_timeline.TotalFrames, phSummary.StepStartFrame, phSummary.StepEndFrame,
                    phSummary.CancelStartFrame, phSummary.CancelEndFrame);

                const float totalF = static_cast<float>(std::max(m_timeline.TotalFrames, 1));
                if (ImGui::BeginTable("NotifyTracks", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
                {
                    ImGui::TableSetupColumn("イベント名", ImGuiTableColumnFlags_WidthFixed, 145.0f);
                    ImGui::TableSetupColumn("種別", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                    ImGui::TableSetupColumn("フレーム", ImGuiTableColumnFlags_WidthFixed, 105.0f);
                    ImGui::TableSetupColumn("タイムライン (0F 〜 終了 | バーをドラッグで移動・伸縮)");
                    ImGui::TableHeadersRow();

                    // Row 0: Aligned Phase Bar (shares exact Column 3 X & width with all Notify bars below!)
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "フェーズ区分");
                    ImGui::TextDisabled("踏み込み / 猶予");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::TextDisabled("フェーズ");
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextDisabled("溜:%d 攻:%d", m_timeline.Phases.WindupEndFrame, m_timeline.Phases.ActiveEndFrame);
                    ImGui::TableSetColumnIndex(3);
                    DrawPhaseTimelineBar(isPlayMode);

                    for (Engine::i32 i = 0; i < static_cast<Engine::i32>(m_timeline.Events.size()); ++i)
                    {
                        auto& ev = m_timeline.Events[static_cast<std::size_t>(i)];
                        ImGui::PushID(i);
                        ImGui::TableNextRow();

                        ImGui::TableSetColumnIndex(0);
                        const bool isSelected = (m_selectedEvent == i);
                        if (ImGui::Selectable(ev.Name.c_str(), isSelected))
                        {
                            m_selectedEvent = i;
                        }

                        ImGui::TableSetColumnIndex(1);
                        const char* typeName = "その他";
                        ImU32 barColor = IM_COL32(140, 140, 140, 220);
                        switch (ev.Type)
                        {
                        case Engine::Animation::NotifyTrackType::HitBox:
                            typeName = "攻撃判定";
                            barColor = IM_COL32(225, 62, 62, 225);
                            break;
                        case Engine::Animation::NotifyTrackType::VFX:
                            typeName = "VFX";
                            barColor = IM_COL32(58, 185, 240, 225);
                            break;
                        case Engine::Animation::NotifyTrackType::Audio:
                            typeName = "効果音";
                            barColor = IM_COL32(82, 208, 115, 225);
                            break;
                        default:
                            break;
                        }
                        ImGui::TextUnformatted(typeName);

                        ImGui::TableSetColumnIndex(2);
                        ImGui::SetNextItemWidth(-1.0f);
                        if (ImGui::DragIntRange2("##Range", &ev.StartFrame, &ev.EndFrame, 0.25f, 0, m_timeline.TotalFrames))
                        {
                            ev.StartFrame = std::clamp(ev.StartFrame, 0, m_timeline.TotalFrames);
                            ev.EndFrame = std::clamp(ev.EndFrame, ev.StartFrame, m_timeline.TotalFrames);
                            m_selectedEvent = i;
                        }

                        ImGui::TableSetColumnIndex(3);
                        const ImVec2 cellMin = ImGui::GetCursorScreenPos();
                        const float cellWidth = std::max(ImGui::GetContentRegionAvail().x, 80.0f);
                        const float cellHeight = ImGui::GetTextLineHeight() + 6.0f;
                        ImDrawList* drawList = ImGui::GetWindowDrawList();

                        const float x0 = cellMin.x + (static_cast<float>(ev.StartFrame) / totalF) * cellWidth;
                        const float x1 = cellMin.x + (static_cast<float>(ev.EndFrame) / totalF) * cellWidth;
                        const float playX = cellMin.x + (std::clamp(m_currentFrame, 0.0f, totalF) / totalF) * cellWidth;

                        drawList->AddRectFilled(
                            cellMin, ImVec2(cellMin.x + cellWidth, cellMin.y + cellHeight), IM_COL32(30, 33, 40, 255), 2.0f);
                        for (int f = 10; f < m_timeline.TotalFrames; f += 10)
                        {
                            const float gx = cellMin.x + (static_cast<float>(f) / totalF) * cellWidth;
                            drawList->AddLine(
                                ImVec2(gx, cellMin.y), ImVec2(gx, cellMin.y + cellHeight), IM_COL32(52, 56, 66, 255), 1.0f);
                        }

                        const float barX1 = std::max(x1, x0 + 8.0f);
                        drawList->AddRectFilled(
                            ImVec2(x0, cellMin.y + 2.0f), ImVec2(barX1, cellMin.y + cellHeight - 2.0f), barColor, 3.0f);
                        if (isSelected)
                        {
                            drawList->AddRect(
                                ImVec2(x0, cellMin.y + 2.0f), ImVec2(barX1, cellMin.y + cellHeight - 2.0f),
                                IM_COL32(255, 240, 120, 255), 3.0f, 0, 1.8f);
                        }
                        drawList->AddRectFilled(
                            ImVec2(x0, cellMin.y + 3.0f), ImVec2(x0 + 3.0f, cellMin.y + cellHeight - 3.0f), IM_COL32(255, 255, 255, 180));
                        drawList->AddRectFilled(
                            ImVec2(barX1 - 3.0f, cellMin.y + 3.0f), ImVec2(barX1, cellMin.y + cellHeight - 3.0f), IM_COL32(255, 255, 255, 180));

                        drawList->AddLine(
                            ImVec2(playX, cellMin.y), ImVec2(playX, cellMin.y + cellHeight), IM_COL32(255, 225, 65, 255), 2.0f);

                        ImGui::InvisibleButton("##TrackArea", ImVec2(cellWidth, cellHeight));
                        const bool hovered = ImGui::IsItemHovered();
                        const ImVec2 mousePos = ImGui::GetIO().MousePos;
                        const float handleHitPx = 7.0f;

                        if (hovered && m_draggingEvent < 0)
                        {
                            if (std::abs(mousePos.x - x0) <= handleHitPx || std::abs(mousePos.x - barX1) <= handleHitPx)
                            {
                                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                            }
                            else if (mousePos.x > x0 && mousePos.x < barX1)
                            {
                                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                            }
                        }

                        if (ImGui::IsItemActivated())
                        {
                            m_selectedEvent = i;
                            if (std::abs(mousePos.x - x0) <= handleHitPx)
                            {
                                m_draggingEvent = i;
                                m_dragMode = DragMode::ResizeStart;
                            }
                            else if (std::abs(mousePos.x - barX1) <= handleHitPx)
                            {
                                m_draggingEvent = i;
                                m_dragMode = DragMode::ResizeEnd;
                            }
                            else if (mousePos.x >= x0 && mousePos.x <= barX1)
                            {
                                m_draggingEvent = i;
                                m_dragMode = DragMode::Move;
                            }
                            else if (!isPlayMode)
                            {
                                const float ratio = std::clamp((mousePos.x - cellMin.x) / cellWidth, 0.0f, 1.0f);
                                m_currentFrame = ratio * totalF;
                                m_playing = false;
                            }

                            m_dragAnchorMouseX = mousePos.x;
                            m_dragOrigStart = ev.StartFrame;
                            m_dragOrigEnd = ev.EndFrame;
                        }

                        if (m_draggingEvent == i && ImGui::IsMouseDown(ImGuiMouseButton_Left))
                        {
                            const float deltaPx = mousePos.x - m_dragAnchorMouseX;
                            const Engine::i32 deltaFrames = static_cast<Engine::i32>(std::round((deltaPx / cellWidth) * totalF));
                            const Engine::i32 span = m_dragOrigEnd - m_dragOrigStart;

                            if (m_dragMode == DragMode::Move)
                            {
                                const Engine::i32 newStart = std::clamp(m_dragOrigStart + deltaFrames, 0, m_timeline.TotalFrames - span);
                                ev.StartFrame = newStart;
                                ev.EndFrame = newStart + span;
                            }
                            else if (m_dragMode == DragMode::ResizeStart)
                            {
                                ev.StartFrame = std::clamp(m_dragOrigStart + deltaFrames, 0, ev.EndFrame);
                            }
                            else if (m_dragMode == DragMode::ResizeEnd)
                            {
                                ev.EndFrame = std::clamp(m_dragOrigEnd + deltaFrames, ev.StartFrame, m_timeline.TotalFrames);
                            }
                        }

                        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                        {
                            m_draggingEvent = -1;
                            m_dragMode = DragMode::None;
                        }

                        ImGui::PopID();
                    }

                    ImGui::EndTable();
                }
            }
            ImGui::End();
        }

        // Always keep live Timeline / Inspector HitBox edits synced into ActionLibrary (<CharId>.actions.json)!
        if (!isPlayMode)
        {
            SyncToBoundAction(actionLibrary);
        }

        // Sync target entity Animator pose in Edit Mode & preview Audio/VFX notifies on playback
        if (!isPlayMode && targetEntity && targetMesh && targetMesh->GetSkeleton().HasBones())
        {
            targetEntity->Animator.Enabled = true;
            targetEntity->Animator.ActiveClipName = m_timeline.ClipName;
            targetEntity->Animator.SetFrame(m_currentFrame, static_cast<float>(m_timeline.FrameRate));

            const auto* clip = targetMesh->FindAnimationClip(m_timeline.ClipName);
            targetEntity->Animator.EvaluatePose(targetMesh->GetSkeleton(), clip);

            if (m_playing)
            {
                if (m_prevEditFrame < 0.0f || m_currentFrame < m_prevEditFrame)
                {
                    m_previewNotifySystem.ResetState();
                }
                m_previewNotifySystem.UpdateRuntimeNotifies(
                    m_timeline,
                    targetMesh->GetSkeleton(),
                    targetEntity->Animator,
                    targetEntity->Transform.WorldMatrix,
                    m_currentFrame);

                for (const auto& aud : m_previewNotifySystem.GetTriggeredAudioThisFrame())
                {
                    audioManager.PlaySE(aud.AssetPath, aud.Volume, 1.0f);
                }
                for (const auto& vfx : m_previewNotifySystem.GetTriggeredVFXThisFrame())
                {
                    if (!vfx.AssetPath.empty())
                    {
                        ParticlePass.SpawnEffect(vfx.AssetPath, vfx.WorldPosition);
                    }
                }
                m_prevEditFrame = m_currentFrame;
            }
            else
            {
                m_previewNotifySystem.ResetState();
                m_prevEditFrame = -1.0f;
            }
        }
        else
        {
            m_previewNotifySystem.ResetState();
            m_prevEditFrame = -1.0f;
        }

        // 3D Real-time Visualization of HitBoxes (in Edit Mode only; Play Mode draws runtime HitBoxes via CombatSystem)
        if (!isPlayMode && targetEntity && targetMesh && targetMesh->GetSkeleton().HasBones() && targetEntity->Animator.HasEvaluatedPose())
        {
            const auto hitBoxes = Engine::Animation::AnimationNotifySystem::EvaluateHitBoxVolumes(
                m_timeline,
                targetMesh->GetSkeleton(),
                targetEntity->Animator,
                targetEntity->Transform.WorldMatrix,
                m_currentFrame,
                m_selectedEvent);

            for (const auto& hb : hitBoxes)
            {
                const System::Math::Vector4 color = hb.IsActive
                    ? (hb.IsUnblockable ? System::Math::Vector4{ 1.50f, 0.42f, 0.05f, 1.0f } : System::Math::Vector4{ 1.38f, 0.14f, 0.20f, 1.0f })
                    : System::Math::Vector4{ 1.35f, 0.96f, 0.14f, 0.96f };

                switch (hb.Shape)
                {
                case Engine::Animation::HitBoxShape::Sphere:
                    DebugPass.DrawSphere(hb.WorldCenter, hb.Radius, color, 20, false);
                    break;
                case Engine::Animation::HitBoxShape::Capsule:
                    if (hb.CapsuleHalfHeight > 1e-4f)
                        DebugPass.DrawCapsule(hb.WorldCenter, hb.BoneWorldMatrix, hb.Radius, hb.CapsuleHalfHeight, color, 18, false);
                    else
                        DebugPass.DrawSphere(hb.WorldCenter, hb.Radius, color, 20, false);
                    break;
                case Engine::Animation::HitBoxShape::Box:
                    DebugPass.DrawOBB(hb.WorldCenter, hb.BoxHalfExtents, hb.BoneWorldMatrix, color, false);
                    break;
                case Engine::Animation::HitBoxShape::Fan:
                    DebugPass.DrawFan(hb.WorldCenter, hb.BoneWorldMatrix, hb.Radius, hb.FanAngleDegrees, hb.FanHeight, color, 18, false);
                    break;
                }
            }

            for (std::size_t i = 0; i < m_timeline.Events.size(); ++i)
            {
                const auto& ev = m_timeline.Events[i];
                if (ev.Type != Engine::Animation::NotifyTrackType::VFX)
                {
                    continue;
                }
                const bool active = (m_currentFrame >= static_cast<float>(ev.StartFrame)) &&
                                    (m_currentFrame <= static_cast<float>(ev.EndFrame));
                const bool selected = (static_cast<Engine::i32>(i) == m_selectedEvent);
                if (!active && !selected)
                {
                    continue;
                }

                const auto boneWorld = targetEntity->Animator.GetBoneWorldMatrix(
                    targetMesh->GetSkeleton(), ev.VFX.BoneName, targetEntity->Transform.WorldMatrix);
                const DirectX::XMVECTOR localOff = DirectX::XMVectorSet(
                    ev.VFX.LocalOffset.X, ev.VFX.LocalOffset.Y, ev.VFX.LocalOffset.Z, 1.0f);
                const auto worldPos = System::Math::Vector3::FromXMVector(
                    DirectX::XMVector3TransformCoord(localOff, boneWorld.ToXMMatrix()));

                const System::Math::Vector4 vfxColor = active
                    ? System::Math::Vector4{ 0.18f, 0.88f, 1.0f, 0.95f }
                    : System::Math::Vector4{ 0.18f, 0.88f, 1.0f, 0.45f };
                DebugPass.DrawSphere(worldPos, 0.14f, vfxColor, 12, false);

                if (ev.VFX.EnableWeaponTrail)
                {
                    const auto& skel = targetMesh->GetSkeleton();
                    System::Math::Vector3 baseWS{};
                    System::Math::Vector3 tipWS{};
                    if (skel.FindBoneIndex("SwordBase") >= 0 && skel.FindBoneIndex("SwordTip") >= 0)
                    {
                        const auto baseMat = targetEntity->Animator.GetBoneWorldMatrix(skel, "SwordBase", targetEntity->Transform.WorldMatrix);
                        const auto tipMat = targetEntity->Animator.GetBoneWorldMatrix(skel, "SwordTip", targetEntity->Transform.WorldMatrix);
                        baseWS = { baseMat.M._41, baseMat.M._42, baseMat.M._43 };
                        tipWS = { tipMat.M._41, tipMat.M._42, tipMat.M._43 };
                    }
                    else
                    {
                        const auto handMat = targetEntity->Animator.GetBoneWorldMatrix(skel, ev.VFX.BoneName, targetEntity->Transform.WorldMatrix);
                        baseWS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(0.0f, 0.0f, 0.24f, 1.0f), handMat.ToXMMatrix()));
                        tipWS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(DirectX::XMVectorSet(0.0f, 0.0f, 1.15f, 1.0f), handMat.ToXMMatrix()));
                    }
                    const System::Math::Vector4 trailPreviewColor = active
                        ? ev.VFX.TrailColor
                        : System::Math::Vector4{ ev.VFX.TrailColor.X, ev.VFX.TrailColor.Y, ev.VFX.TrailColor.Z, 0.45f };
                    DebugPass.DrawLine(baseWS, tipWS, trailPreviewColor, false);
                }
            }
        }
    }

    void TimelineWindow::DrawSelectedNotifyInspector(const Engine::Animation::Skeleton* skeleton)
    {
        if (!HasSelectedEvent())
        {
            return;
        }

        auto& ev = m_timeline.Events[static_cast<std::size_t>(m_selectedEvent)];

        if (!ImGui::CollapsingHeader("タイムライン通知詳細 (選択中イベント)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return;
        }

        char nameBuf[128]{};
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", ev.Name.c_str());
        if (ImGui::InputText("通知名", nameBuf, sizeof(nameBuf)))
        {
            ev.Name = nameBuf;
        }

        ImGui::DragIntRange2("有効フレーム", &ev.StartFrame, &ev.EndFrame, 0.25f, 0, m_timeline.TotalFrames);

        auto drawBoneCombo = [&](const char* label, std::string& boneName)
        {
            if (skeleton && skeleton->HasBones())
            {
                if (ImGui::BeginCombo(label, boneName.c_str()))
                {
                    for (const auto& b : skeleton->Bones)
                    {
                        const bool isSel = (b.Name == boneName);
                        if (ImGui::Selectable(b.Name.c_str(), isSel))
                        {
                            boneName = b.Name;
                        }
                        if (isSel)
                        {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }
            }
            else
            {
                char boneBuf[128]{};
                std::snprintf(boneBuf, sizeof(boneBuf), "%s", boneName.c_str());
                if (ImGui::InputText(label, boneBuf, sizeof(boneBuf)))
                {
                    boneName = boneBuf;
                }
            }
        };

        if (ev.Type == Engine::Animation::NotifyTrackType::HitBox)
        {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.42f, 1.0f), "攻撃判定 (HitBox) 設定");
            ImGui::Checkbox("ボーン追従 (OFFでキャラ基準)", &ev.HitBox.AttachToBone);
            if (ev.HitBox.AttachToBone)
            {
                drawBoneCombo("追従ボーン", ev.HitBox.BoneName);
            }
            static const char* kShapes[] = { "球体 (Sphere)", "カプセル (Capsule)", "箱型 (Box/OBB)", "扇形 (Fan)" };
            int shapeIdx = static_cast<int>(ev.HitBox.Shape);
            if (ImGui::Combo("判定形状", &shapeIdx, kShapes, 4))
            {
                ev.HitBox.Shape = static_cast<Engine::Animation::HitBoxShape>(shapeIdx);
            }
            ImGui::DragFloat3("オフセット座標", &ev.HitBox.LocalOffset.X, 0.02f);
            if (ev.HitBox.Shape == Engine::Animation::HitBoxShape::Box)
            {
                ImGui::DragFloat3("箱サイズ (半径)", &ev.HitBox.BoxHalfExtents.X, 0.02f, 0.05f, 10.0f);
            }
            else
            {
                ImGui::DragFloat("半径 (m)", &ev.HitBox.Radius, 0.02f, 0.05f, 12.0f);
                if (ev.HitBox.Shape == Engine::Animation::HitBoxShape::Capsule)
                {
                    ImGui::DragFloat("カプセル長さ(半分)", &ev.HitBox.CapsuleHalfHeight, 0.01f, 0.0f, 5.0f);
                }
                else if (ev.HitBox.Shape == Engine::Animation::HitBoxShape::Fan)
                {
                    ImGui::SliderFloat("扇の角度 (度)", &ev.HitBox.FanAngleDegrees, 15.0f, 360.0f);
                    ImGui::DragFloat("扇の高さ (m)", &ev.HitBox.FanHeight, 0.05f, 0.3f, 6.0f);
                }
            }
            ImGui::DragFloat("ダメージ倍率", &ev.HitBox.DamageMultiplier, 0.05f, 0.1f, 20.0f);
            ImGui::DragFloat("ヒットストップ (秒)", &ev.HitBox.HitStopSeconds, 0.005f, 0.0f, 0.5f);
            ImGui::DragFloat("ノックバック強度", &ev.HitBox.KnockbackForce, 0.2f, 0.0f, 30.0f);
            ImGui::Checkbox("ガード不能攻撃", &ev.HitBox.IsUnblockable);
        }
        else if (ev.Type == Engine::Animation::NotifyTrackType::VFX)
        {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "VFXエフェクト設定");
            drawBoneCombo("発生ボーン", ev.VFX.BoneName);
            ImGui::DragFloat3("発生オフセット", &ev.VFX.LocalOffset.X, 0.02f);
            char pathBuf[260]{};
            std::snprintf(pathBuf, sizeof(pathBuf), "%s", ev.VFX.VFXAssetPath.c_str());
            if (ImGui::InputText("VFX JSONパス", pathBuf, sizeof(pathBuf)))
            {
                ev.VFX.VFXAssetPath = pathBuf;
            }
            ImGui::Separator();
            ImGui::Checkbox("剣閃トレイルを表示", &ev.VFX.EnableWeaponTrail);
            if (ev.VFX.EnableWeaponTrail)
            {
                ImGui::ColorEdit4("トレイル色", &ev.VFX.TrailColor.X);
                ImGui::SliderFloat("トレイル幅倍率", &ev.VFX.TrailWidthScale, 0.25f, 2.5f);
                ImGui::SliderFloat("発光強度 (HDR)", &ev.VFX.TrailEmissiveIntensity, 0.5f, 8.0f);
            }
        }
        else if (ev.Type == Engine::Animation::NotifyTrackType::Audio)
        {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.42f, 0.92f, 0.55f, 1.0f), "効果音 (SE) 設定");
            char pathBuf[260]{};
            std::snprintf(pathBuf, sizeof(pathBuf), "%s", ev.Audio.AudioAssetPath.c_str());
            if (ImGui::InputText("SEキー / WAVパス", pathBuf, sizeof(pathBuf)))
            {
                ev.Audio.AudioAssetPath = pathBuf;
            }
            ImGui::SliderFloat("音量", &ev.Audio.Volume, 0.0f, 1.0f);
        }
    }
} // namespace Editor

#endif // WITH_EDITOR
