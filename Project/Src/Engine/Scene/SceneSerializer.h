#pragma once

#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <filesystem>

namespace Engine::Serialization
{
    class SceneSerializer final
    {
    public:
        static bool SaveScene(
            const std::filesystem::path& path,
            const Scene::World& world,
            const Rendering::SceneCamera& editorCamera);

        static bool LoadScene(
            const std::filesystem::path& path,
            Scene::World& outWorld,
            Rendering::SceneCamera& outEditorCamera);
    };
} // namespace Engine::Serialization
