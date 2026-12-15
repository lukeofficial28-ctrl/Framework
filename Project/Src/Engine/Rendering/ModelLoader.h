#pragma once

#include "Engine/Rendering/Mesh.h"

#include <filesystem>

namespace Engine::Rendering
{
    class GLTFLoader final
    {
    public:
        // Loads .gltf or .glb (vertices, normals, UVs, vertex colors, joints/weights, materials, skeleton)
        static bool LoadFromFile(const std::filesystem::path& path, MeshData& outMesh);
    };
} // namespace Engine::Rendering
