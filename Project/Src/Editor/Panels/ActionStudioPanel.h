#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Editor/Panels/ActionTimelinePanel.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"

#include <functional>
#include <string>

namespace Editor
{
    class ActionStudioWindow final
    {
    public:
        using LaunchTestLabCallback = std::function<void(const std::string& characterId)>;

        void SetLaunchTestLabCallback(LaunchTestLabCallback cb) { m_launchTestLabCb = std::move(cb); }

        void Draw(
            bool isPlayMode,
            Engine::Serialization::ActionLibrary& actionLibrary,
            TimelineWindow& timelineWindow,
            Engine::Rendering::MeshLibrary& meshLibrary,
            Engine::Scene::World& world,
            Engine::Scene::EntityId& inOutSelectedEntity);

    private:
        void SelectCharacter(
            const std::string& characterId,
            Engine::Serialization::ActionLibrary& actionLibrary,
            TimelineWindow& timelineWindow);

        void SelectAction(
            Engine::i32 actionIndex,
            Engine::Serialization::ActionLibrary& actionLibrary,
            TimelineWindow& timelineWindow);

        std::string m_selectedCharId;
        Engine::i32 m_selectedActionIdx = -1;
        bool m_syncedToTimeline = false;
        std::string m_statusMessage;
        LaunchTestLabCallback m_launchTestLabCb;
    };
} // namespace Editor

#endif // WITH_EDITOR
