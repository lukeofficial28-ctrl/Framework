#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "System/Core/Math.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <string>
#include <vector>

namespace Editor
{
    class NavigationWindow final
    {
    public:
        void Draw(
            Engine::Scene::World& world,
            Engine::Rendering::RenderPipeline& renderPipeline,
            const std::filesystem::path& defaultNavCachePath);

    private:
        std::vector<System::Math::Vector3> m_testPath;
        std::string m_statusMessage;
        bool m_showTestPath = false;
    };
} // namespace Editor

#endif // WITH_EDITOR
