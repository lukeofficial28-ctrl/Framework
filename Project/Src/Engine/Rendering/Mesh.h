#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GpuBuffer.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Math.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Rendering
{
    struct Vertex3D
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Normal{ 0.0f, 1.0f, 0.0f };
        System::Math::Vector2 TexCoord{ 0.0f, 0.0f };
        System::Math::Vector4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::array<u32, 4> Joints{ 0, 0, 0, 0 };
        System::Math::Vector4 Weights{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    struct TextureDataRGBA8
    {
        u32 Width = 0;
        u32 Height = 0;
        std::vector<u8> Pixels;

        [[nodiscard]] bool IsValid() const noexcept
        {
            return Width > 0 && Height > 0 && Pixels.size() >= static_cast<std::size_t>(Width) * Height * 4u;
        }
    };

    struct SubMesh
    {
        u32 IndexOffset = 0;
        u32 IndexCount = 0;
        System::Math::Vector4 BaseColor{ 1.0f, 1.0f, 1.0f, 1.0f };
        System::Math::Vector3 EmissiveFactor{ 0.0f, 0.0f, 0.0f };
        f32 Metallic = 0.0f;
        f32 Roughness = 0.5f;
        i32 BaseColorTextureIndex = -1;
        i32 EmissiveTextureIndex = -1;
        std::string MaterialName;
    };

    struct MeshData
    {
        std::string Name;
        std::string SourcePath;
        std::vector<Vertex3D> Vertices;
        std::vector<u32> Indices;
        std::vector<SubMesh> SubMeshes;
        std::vector<TextureDataRGBA8> Textures;
        Animation::Skeleton Skeleton;
        std::vector<Animation::AnimationClip> Animations;

        [[nodiscard]] bool IsValid() const noexcept { return !Vertices.empty() && !Indices.empty(); }
    };

    class GPUMesh final : public System::Core::NonCopyable
    {
    public:
        bool Upload(System::RHI::GraphicsDevice& device, const MeshData& meshData);
        void Shutdown(System::RHI::GraphicsDevice* device = nullptr);

        [[nodiscard]] const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView() const noexcept { return m_vbView; }
        [[nodiscard]] const D3D12_INDEX_BUFFER_VIEW& GetIndexBufferView() const noexcept { return m_ibView; }
        [[nodiscard]] const std::vector<SubMesh>& GetSubMeshes() const noexcept { return m_subMeshes; }
        [[nodiscard]] const Animation::Skeleton& GetSkeleton() const noexcept { return m_skeleton; }
        [[nodiscard]] const std::vector<Animation::AnimationClip>& GetAnimations() const noexcept { return m_animations; }
        [[nodiscard]] const Animation::AnimationClip* FindAnimationClip(std::string_view clipName) const noexcept;
        [[nodiscard]] System::RHI::DescriptorAllocation GetTextureSRV(i32 textureIndex) const noexcept;
        [[nodiscard]] u32 GetVertexCount() const noexcept { return m_vertexCount; }
        [[nodiscard]] u32 GetIndexCount() const noexcept { return m_indexCount; }
        [[nodiscard]] const System::Math::Vector3& GetBoundsMin() const noexcept { return m_boundsMin; }
        [[nodiscard]] const System::Math::Vector3& GetBoundsMax() const noexcept { return m_boundsMax; }
        [[nodiscard]] bool IsValid() const noexcept { return m_vertexBuffer.IsValid() && m_indexBuffer.IsValid(); }

        // Downward vertical raycast in mesh local space (used for multi-height Stage Ground / Ramp walking).
        [[nodiscard]] bool RaycastDownLocal(
            const System::Math::Vector3& localOrigin,
            f32 maxDist,
            f32& outHitDist) const noexcept;
        // General 3D segment raycast in mesh local space (used for camera spring-arm building/wall occlusion).
        // Returns true if segment [localOrigin, localEnd] hits a triangle, writing closest fraction in [0, 1].
        [[nodiscard]] bool RaycastSegmentLocal(
            const System::Math::Vector3& localOrigin,
            const System::Math::Vector3& localEnd,
            f32& outHitFraction,
            f32 minFraction = 0.02f) const noexcept;
        [[nodiscard]] bool HasCollisionGeometry() const noexcept { return !m_collisionPositions.empty() && m_collisionIndices.size() >= 3; }
        [[nodiscard]] const std::vector<System::Math::Vector3>& GetCollisionPositions() const noexcept { return m_collisionPositions; }
        [[nodiscard]] const std::vector<u32>& GetCollisionIndices() const noexcept { return m_collisionIndices; }

    private:
        struct GPUTextureSlot
        {
            System::RHI::ComPtr<ID3D12Resource> Resource;
            System::RHI::DescriptorAllocation SRV{};
        };

        System::RHI::GPUBuffer m_vertexBuffer;
        System::RHI::GPUBuffer m_indexBuffer;
        D3D12_VERTEX_BUFFER_VIEW m_vbView{};
        D3D12_INDEX_BUFFER_VIEW m_ibView{};
        std::vector<SubMesh> m_subMeshes;
        std::vector<GPUTextureSlot> m_textures;
        Animation::Skeleton m_skeleton;
        std::vector<Animation::AnimationClip> m_animations;
        std::vector<System::Math::Vector3> m_collisionPositions;
        std::vector<u32> m_collisionIndices;
        System::Math::Vector3 m_boundsMin{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 m_boundsMax{ 0.0f, 0.0f, 0.0f };
        u32 m_vertexCount = 0;
        u32 m_indexCount = 0;
    };
} // namespace Engine::Rendering
