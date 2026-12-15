#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Editor/Panels/ActionTimelinePanel.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/MasterDataManager.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Editor
{
    class InspectorWindow final
    {
    public:
        static void DrawSelectedColliderDebug(
            Engine::Scene::EntityId selectedEntityId,
            const Engine::Scene::World& world,
            Engine::Rendering::DebugPass& DebugPass);

        static void Draw(
            bool isPlayMode,
            Engine::Scene::EntityId& inOutSelectedEntity,
            int& inOutGizmoOperation,
            int& inOutGizmoMode,
            char* meshPathBuffer,
            std::size_t meshPathBufferSize,
            const std::vector<std::string>& discoveredArtModels,
            TimelineWindow& timelineWindow,
            System::RHI::GraphicsDevice& graphicsDevice,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Rendering::SceneCamera& sceneCamera,
            Engine::Scene::World& world,
            const Engine::Serialization::MasterDataManager& masterData,
            const std::function<void()>& masterDataReloadCallback);
    };
} // namespace Editor

#endif // WITH_EDITOR
