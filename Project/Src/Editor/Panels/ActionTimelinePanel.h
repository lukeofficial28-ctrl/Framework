#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Engine/Animation/AnimationNotifySystem.h"
#include "Engine/Animation/Skeleton.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"

#include <filesystem>
#include <string>

namespace Editor
{
    class TimelineWindow final
    {
    public:
        TimelineWindow() = default;

        void Initialize(const std::filesystem::path& timelinesDirectory, const std::filesystem::path& defaultTimelinePath);

        // Draws Timeline UI (when drawWindow is true), binds directly to the selected character's
        // ActionLibrary JSON (<CharacterId>.actions.json), drives target entity Animator in Edit Mode,
        // previews Audio/VFX notifies on playback, and renders 3D HitBox previews.
        void DrawAndSync(
            float deltaTimeSec,
            bool isPlayMode,
            bool drawWindow,
            Engine::Scene::EntityId selectedEntityId,
            Engine::Scene::World& world,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Rendering::MeshLibrary& meshLibrary,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::DebugPass& DebugPass,
            Engine::Audio::AudioManager& audioManager);

        void DrawSelectedNotifyInspector(const Engine::Animation::Skeleton* skeleton);

        // Loads an ActionAsset timeline from Action Studio directly into the Timeline Editor & binds its owner JSON.
        void LoadActionTimeline(
            const Engine::Animation::AnimationClipTimeline& timeline,
            const std::string& labelOverride = {},
            const std::string& boundCharacterId = {},
            Engine::i32 boundActionIndex = -1);

        // Immediately syncs current timeline edits into ActionLibrary and saves <CharacterId>.actions.json to disk.
        bool SaveBoundActionSet(Engine::Serialization::ActionLibrary& actionLibrary);

        [[nodiscard]] const std::string& GetBoundCharacterId() const noexcept { return m_boundCharacterId; }
        [[nodiscard]] Engine::i32 GetBoundActionIndex() const noexcept { return m_boundActionIndex; }
        void PlayFromStart() noexcept
        {
            m_currentFrame = 0.0f;
            m_playing = true;
            m_previewNotifySystem.ResetState();
            m_prevEditFrame = -1.0f;
        }

        [[nodiscard]] Engine::Animation::AnimationClipTimeline& GetTimeline() noexcept { return m_timeline; }
        [[nodiscard]] const Engine::Animation::AnimationClipTimeline& GetTimeline() const noexcept { return m_timeline; }
        [[nodiscard]] float GetCurrentFrame() const noexcept { return m_currentFrame; }
        [[nodiscard]] Engine::i32 GetSelectedEventIndex() const noexcept { return m_selectedEvent; }
        [[nodiscard]] bool HasSelectedEvent() const noexcept
        {
            return m_selectedEvent >= 0 && static_cast<std::size_t>(m_selectedEvent) < m_timeline.Events.size();
        }
        void ClearSelection() noexcept { m_selectedEvent = -1; }

    private:
        enum class DragMode : Engine::u8
        {
            None = 0,
            Move,
            ResizeStart,
            ResizeEnd
        };

        void DrawPhaseTimelineBar(bool isPlayMode);
        std::filesystem::path BuildTimelinePathForClip(const std::string& clipName) const;
        void SwitchToClip(
            const Engine::Animation::AnimationClip& clip,
            Engine::Serialization::ActionLibrary* actionLibrary,
            Engine::Animation::CharacterActionSet* boundSet);
        void SyncToBoundAction(Engine::Serialization::ActionLibrary& actionLibrary);

        std::filesystem::path m_timelinesDir;
        std::filesystem::path m_timelinePath;
        Engine::Animation::AnimationClipTimeline m_timeline;
        std::string m_activeActionLabel;
        std::string m_boundCharacterId;
        Engine::i32 m_boundActionIndex = -1;
        Engine::Scene::EntityId m_lastTargetEntityId{};
        std::string m_saveStatusMessage;
        float m_saveStatusTimer = 0.0f;
        float m_currentFrame = 0.0f;
        bool m_playing = false;
        bool m_looping = true;
        Engine::i32 m_selectedEvent = 0;

        Engine::i32 m_draggingEvent = -1;
        DragMode m_dragMode = DragMode::None;
        float m_dragAnchorMouseX = 0.0f;
        Engine::i32 m_dragOrigStart = 0;
        Engine::i32 m_dragOrigEnd = 0;

        // Interactive phase bar divider dragging (0=None, 1=WindupEnd, 2=ActiveEnd)
        int m_phaseDragMode = 0;

        // Edit Mode Audio/VFX preview playback tracker
        Engine::Animation::AnimationNotifySystem m_previewNotifySystem;
        float m_prevEditFrame = -1.0f;
    };
} // namespace Editor

#endif // WITH_EDITOR
