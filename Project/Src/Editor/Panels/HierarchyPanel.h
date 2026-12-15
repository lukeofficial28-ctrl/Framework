#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Engine/Scene/World.h"

namespace Editor
{
    class HierarchyWindow final
    {
    public:
        static void Draw(
            bool isPlayMode,
            Engine::Scene::World& world,
            Engine::Scene::EntityId& inOutSelectedEntity,
            char* outMeshPathBuffer,
            std::size_t meshPathBufferSize);
    };
} // namespace Editor

#endif // WITH_EDITOR
