#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <string>

namespace Engine::Scene
{
    struct MeshRendererComponent
    {
        bool Enabled = false;
        std::string MeshAssetPath;
        System::Math::Vector4 BaseColor{ 1.0f, 1.0f, 1.0f, 1.0f };
        System::Math::Vector3 EmissiveColor{ 0.0f, 0.0f, 0.0f };      // Additive uniform flash (hit flash / i-frame shimmer)
        System::Math::Vector3 EmissiveTint{ 1.0f, 1.0f, 1.0f };       // Multiplier tint for glTF emissiveTexture map
        f32 EmissiveMapIntensity = 2.0f;                      // HDR intensity for glTF emissiveTexture map (eyes, sword blade, enemy Omen glow)
        f32 Metallic = 0.1f;
        f32 Roughness = 0.5f;
        f32 SurfaceWeathering = 0.0f;                         // 0..1 world-space concrete grime/cracks/puddles/seams
        bool CastShadow = true;
        bool MeshCollider = false;
    };
} // namespace Engine::Scene
