#pragma once

#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/Mesh.h"

namespace Engine::Rendering
{
    class PrimitiveMeshGenerator final
    {
    public:
        [[nodiscard]] static MeshData CreateCube(f32 size = 1.0f);
        [[nodiscard]] static MeshData CreateSphere(f32 radius = 0.5f, u32 slices = 24, u32 stacks = 16);
        [[nodiscard]] static MeshData CreateCapsule(f32 radius = 0.35f, f32 cylinderHeight = 1.1f, u32 slices = 24, u32 hemisphereRings = 8);
        [[nodiscard]] static MeshData CreatePlane(f32 width = 10.0f, f32 depth = 10.0f, u32 subdivisions = 1);
        [[nodiscard]] static MeshData CreateHumanoidBlock();
        [[nodiscard]] static MeshData CreateEnemyHumanoidBlock();
        [[nodiscard]] static MeshData CreateConcreteBarricade();
        [[nodiscard]] static MeshData CreateRuinedPillar();
        [[nodiscard]] static MeshData CreateRubbleBlock();
        [[nodiscard]] static MeshData CreateBrokenConduitPylon();
        [[nodiscard]] static MeshData CreateShatteredDebrisField();
    };
} // namespace Engine::Rendering
