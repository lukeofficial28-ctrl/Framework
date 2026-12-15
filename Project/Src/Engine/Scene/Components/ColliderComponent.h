#pragma once

#include "System/Core/Math.h"

namespace Engine::Scene
{
    struct BoxColliderComponent
    {
        bool Enabled = false;
        System::Math::Vector3 CenterOffset{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 HalfExtents{ 0.5f, 0.5f, 0.5f }; // Local half-extents scaled by Transform.Scale
        bool IsStatic = true;
        bool BlockCamera = true;
    };
} // namespace Engine::Scene
