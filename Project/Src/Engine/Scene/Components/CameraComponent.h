#pragma once

#include "System/Core/CoreTypes.h"

namespace Engine::Scene
{
    struct CameraComponent
    {
        bool Enabled = false;
        f32 FOVDegrees = 60.0f;
        f32 NearZ = 0.1f;
        f32 FarZ = 500.0f;
    };
} // namespace Engine::Scene
