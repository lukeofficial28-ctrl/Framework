#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

namespace Engine::Scene
{
    struct DirectionalLightComponent
    {
        bool Enabled = false;
        bool IsPointLight = false;
        System::Math::Vector3 Color{ 1.0f, 0.96f, 0.90f };
        f32 Intensity = 2.2f;
        f32 Radius = 24.0f;
    };
} // namespace Engine::Scene
