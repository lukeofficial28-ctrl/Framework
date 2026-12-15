#include "Engine/Rendering/Mesh.h"
#include "System/Core/Logger.h"

namespace Engine::Rendering
{
    bool GPUMesh::Upload(System::RHI::GraphicsDevice& device, const MeshData& meshData)
    {
        Shutdown(&device);
        ID3D12Device* nativeDevice = device.GetDevice();
        if (!nativeDevice || !meshData.IsValid())
        {
            ENGINE_LOG_ERROR("Rendering", "Cannot upload invalid MeshData.");
            return false;
        }

        const u64 vbSize = static_cast<u64>(meshData.Vertices.size()) * sizeof(Vertex3D);
        const u64 ibSize = static_cast<u64>(meshData.Indices.size()) * sizeof(u32);

        // Coalesce VB + IB (GPU VRAM DEFAULT heap) + all Textures into one single GPU upload batch
        device.BeginTextureUploadBatch();

        System::RHI::ComPtr<ID3D12Resource> vbRes;
        if (!device.CreateDefaultBuffer(
                vbSize,
                meshData.Vertices.data(),
                D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER,
                vbRes))
        {
            device.EndTextureUploadBatch();
            return false;
        }
        m_vertexBuffer.AdoptResource(std::move(vbRes), vbSize);

        System::RHI::ComPtr<ID3D12Resource> ibRes;
        if (!device.CreateDefaultBuffer(
                ibSize,
                meshData.Indices.data(),
                D3D12_RESOURCE_STATE_INDEX_BUFFER,
                ibRes))
        {
            device.EndTextureUploadBatch();
            Shutdown(&device);
            return false;
        }
        m_indexBuffer.AdoptResource(std::move(ibRes), ibSize);

        m_vbView.BufferLocation = m_vertexBuffer.GetGPUVirtualAddress();
        m_vbView.SizeInBytes = static_cast<UINT>(vbSize);
        m_vbView.StrideInBytes = static_cast<UINT>(sizeof(Vertex3D));

        m_ibView.BufferLocation = m_indexBuffer.GetGPUVirtualAddress();
        m_ibView.SizeInBytes = static_cast<UINT>(ibSize);
        m_ibView.Format = DXGI_FORMAT_R32_UINT;

        m_vertexCount = static_cast<u32>(meshData.Vertices.size());
        m_indexCount = static_cast<u32>(meshData.Indices.size());
        m_skeleton = meshData.Skeleton;
        m_animations = meshData.Animations;

        // Compute tight local-space AABB for ALL meshes (enables View & Shadow Frustum Culling!)
        m_collisionPositions.clear();
        m_collisionIndices.clear();
        if (!meshData.Vertices.empty())
        {
            m_boundsMin = meshData.Vertices.front().Position;
            m_boundsMax = meshData.Vertices.front().Position;
            for (const auto& v : meshData.Vertices)
            {
                const auto& p = v.Position;
                m_boundsMin.X = std::min(m_boundsMin.X, p.X);
                m_boundsMin.Y = std::min(m_boundsMin.Y, p.Y);
                m_boundsMin.Z = std::min(m_boundsMin.Z, p.Z);
                m_boundsMax.X = std::max(m_boundsMax.X, p.X);
                m_boundsMax.Y = std::max(m_boundsMax.Y, p.Y);
                m_boundsMax.Z = std::max(m_boundsMax.Z, p.Z);
            }
            if (meshData.Skeleton.HasBones())
            {
                // Generous padding for skeletal animations / weapon reach so animated characters never pop out
                constexpr f32 kSkinPad = 1.15f;
                m_boundsMin.X -= kSkinPad; m_boundsMin.Y -= kSkinPad; m_boundsMin.Z -= kSkinPad;
                m_boundsMax.X += kSkinPad; m_boundsMax.Y += kSkinPad; m_boundsMax.Z += kSkinPad;
            }
            else if (meshData.Indices.size() >= 3)
            {
                // Cache lightweight CPU triangle positions for static environment meshes (Ground / Ramps)
                m_collisionPositions.resize(meshData.Vertices.size());
                for (std::size_t i = 0; i < meshData.Vertices.size(); ++i)
                {
                    m_collisionPositions[i] = meshData.Vertices[i].Position;
                }
                m_collisionIndices = meshData.Indices;
            }
        }

        // Upload embedded/external baseColor textures to GPU in the same coalesced batch
        m_textures.resize(meshData.Textures.size());
        for (std::size_t i = 0; i < meshData.Textures.size(); ++i)
        {
            const auto& texData = meshData.Textures[i];
            if (texData.IsValid())
            {
                device.CreateTexture2DFromRGBA8(
                    texData.Width,
                    texData.Height,
                    texData.Pixels.data(),
                    m_textures[i].Resource,
                    m_textures[i].SRV);
            }
        }
        device.EndTextureUploadBatch();

        if (meshData.SubMeshes.empty())
        {
            SubMesh single{};
            single.IndexOffset = 0;
            single.IndexCount = m_indexCount;
            m_subMeshes.push_back(single);
        }
        else
        {
            m_subMeshes = meshData.SubMeshes;
        }

        return true;
    }

    void GPUMesh::Shutdown(System::RHI::GraphicsDevice* device)
    {
        if (device)
        {
            for (auto& t : m_textures)
            {
                if (t.SRV.IsValid())
                {
                    device->GetSRVHeap().Free(t.SRV);
                }
                t.Resource.Reset();
            }
        }
        m_textures.clear();
        m_vertexBuffer.Shutdown();
        m_indexBuffer.Shutdown();
        m_vbView = {};
        m_ibView = {};
        m_subMeshes.clear();
        m_skeleton.Bones.clear();
        m_animations.clear();
        m_collisionPositions.clear();
        m_collisionIndices.clear();
        m_vertexCount = 0;
        m_indexCount = 0;
    }

    bool GPUMesh::RaycastDownLocal(
        const System::Math::Vector3& localOrigin,
        f32 maxDist,
        f32& outHitDist) const noexcept
    {
        if (m_collisionPositions.empty() || m_collisionIndices.size() < 3)
        {
            return false;
        }
        // Fast AABB early-out
        if (localOrigin.X < m_boundsMin.X - 0.1f || localOrigin.X > m_boundsMax.X + 0.1f ||
            localOrigin.Z < m_boundsMin.Z - 0.1f || localOrigin.Z > m_boundsMax.Z + 0.1f ||
            localOrigin.Y < m_boundsMin.Y - 0.1f || localOrigin.Y - maxDist > m_boundsMax.Y + 0.1f)
        {
            return false;
        }

        bool hitAny = false;
        f32 bestT = maxDist;
        const std::size_t triCount = m_collisionIndices.size() / 3;
        const std::size_t vertCount = m_collisionPositions.size();

        for (std::size_t t = 0; t < triCount; ++t)
        {
            const u32 i0 = m_collisionIndices[t * 3 + 0];
            const u32 i1 = m_collisionIndices[t * 3 + 1];
            const u32 i2 = m_collisionIndices[t * 3 + 2];
            if (i0 >= vertCount || i1 >= vertCount || i2 >= vertCount) continue;

            const auto& v0 = m_collisionPositions[i0];
            const auto& v1 = m_collisionPositions[i1];
            const auto& v2 = m_collisionPositions[i2];

            // Fast 2D XZ bounding rejection for vertical ray (dir = (0, -1, 0))
            const f32 minX = std::min({ v0.X, v1.X, v2.X });
            const f32 maxX = std::max({ v0.X, v1.X, v2.X });
            if (localOrigin.X < minX - 1e-4f || localOrigin.X > maxX + 1e-4f) continue;

            const f32 minZ = std::min({ v0.Z, v1.Z, v2.Z });
            const f32 maxZ = std::max({ v0.Z, v1.Z, v2.Z });
            if (localOrigin.Z < minZ - 1e-4f || localOrigin.Z > maxZ + 1e-4f) continue;

            // 2D barycentric test in XZ plane (double-sided for ground meshes)
            const f32 e1x = v1.X - v0.X, e1z = v1.Z - v0.Z;
            const f32 e2x = v2.X - v0.X, e2z = v2.Z - v0.Z;
            const f32 det = e1x * e2z - e1z * e2x;
            if (std::abs(det) < 1e-6f) continue;

            const f32 px = localOrigin.X - v0.X;
            const f32 pz = localOrigin.Z - v0.Z;
            const f32 invDet = 1.0f / det;
            const f32 u = (px * e2z - pz * e2x) * invDet;
            if (u < -1e-4f || u > 1.0001f) continue;

            const f32 v = (e1x * pz - e1z * px) * invDet;
            if (v < -1e-4f || u + v > 1.0001f) continue;

            const f32 hitY = v0.Y + u * (v1.Y - v0.Y) + v * (v2.Y - v0.Y);
            const f32 dist = localOrigin.Y - hitY;
            if (dist >= 0.0f && dist < bestT)
            {
                bestT = dist;
                hitAny = true;
            }
        }

        if (hitAny)
        {
            outHitDist = bestT;
        }
        return hitAny;
    }

    bool GPUMesh::RaycastSegmentLocal(
        const System::Math::Vector3& localOrigin,
        const System::Math::Vector3& localEnd,
        f32& outHitFraction,
        f32 minFraction) const noexcept
    {
        if (m_collisionPositions.empty() || m_collisionIndices.size() < 3)
        {
            return false;
        }

        const f32 dx = localEnd.X - localOrigin.X;
        const f32 dy = localEnd.Y - localOrigin.Y;
        const f32 dz = localEnd.Z - localOrigin.Z;
        if (dx * dx + dy * dy + dz * dz < 1e-8f)
        {
            return false;
        }

        // Fast Slab Ray-AABB rejection against tight mesh local bounds [0, 1]
        f32 tMin = minFraction;
        f32 tMax = 1.0f;
        auto clipSlab = [&](f32 origin, f32 dir, f32 bMin, f32 bMax) noexcept -> bool
        {
            if (std::abs(dir) < 1e-7f)
            {
                return origin >= bMin - 0.05f && origin <= bMax + 0.05f;
            }
            const f32 invD = 1.0f / dir;
            f32 t0 = (bMin - origin) * invD;
            f32 t1 = (bMax - origin) * invD;
            if (t0 > t1) std::swap(t0, t1);
            tMin = std::max(tMin, t0);
            tMax = std::min(tMax, t1);
            return tMin <= tMax;
        };
        if (!clipSlab(localOrigin.X, dx, m_boundsMin.X, m_boundsMax.X) ||
            !clipSlab(localOrigin.Y, dy, m_boundsMin.Y, m_boundsMax.Y) ||
            !clipSlab(localOrigin.Z, dz, m_boundsMin.Z, m_boundsMax.Z))
        {
            return false;
        }

        const f32 segMinX = std::min(localOrigin.X, localEnd.X) - 0.02f;
        const f32 segMaxX = std::max(localOrigin.X, localEnd.X) + 0.02f;
        const f32 segMinY = std::min(localOrigin.Y, localEnd.Y) - 0.02f;
        const f32 segMaxY = std::max(localOrigin.Y, localEnd.Y) + 0.02f;
        const f32 segMinZ = std::min(localOrigin.Z, localEnd.Z) - 0.02f;
        const f32 segMaxZ = std::max(localOrigin.Z, localEnd.Z) + 0.02f;

        bool hitAny = false;
        f32 bestFrac = 1.0f;
        const std::size_t triCount = m_collisionIndices.size() / 3;
        const std::size_t vertCount = m_collisionPositions.size();

        // Double-sided Moller-Trumbore triangle intersection with per-triangle AABB early-out
        for (std::size_t t = 0; t < triCount; ++t)
        {
            const u32 i0 = m_collisionIndices[t * 3 + 0];
            const u32 i1 = m_collisionIndices[t * 3 + 1];
            const u32 i2 = m_collisionIndices[t * 3 + 2];
            if (i0 >= vertCount || i1 >= vertCount || i2 >= vertCount) continue;

            const auto& v0 = m_collisionPositions[i0];
            const auto& v1 = m_collisionPositions[i1];
            const auto& v2 = m_collisionPositions[i2];

            if (std::max({ v0.X, v1.X, v2.X }) < segMinX || std::min({ v0.X, v1.X, v2.X }) > segMaxX) continue;
            if (std::max({ v0.Y, v1.Y, v2.Y }) < segMinY || std::min({ v0.Y, v1.Y, v2.Y }) > segMaxY) continue;
            if (std::max({ v0.Z, v1.Z, v2.Z }) < segMinZ || std::min({ v0.Z, v1.Z, v2.Z }) > segMaxZ) continue;

            const f32 e1x = v1.X - v0.X, e1y = v1.Y - v0.Y, e1z = v1.Z - v0.Z;
            const f32 e2x = v2.X - v0.X, e2y = v2.Y - v0.Y, e2z = v2.Z - v0.Z;

            const f32 px = dy * e2z - dz * e2y;
            const f32 py = dz * e2x - dx * e2z;
            const f32 pz = dx * e2y - dy * e2x;

            const f32 det = e1x * px + e1y * py + e1z * pz;
            if (std::abs(det) < 1e-7f) continue;

            const f32 invDet = 1.0f / det;
            const f32 tx = localOrigin.X - v0.X;
            const f32 ty = localOrigin.Y - v0.Y;
            const f32 tz = localOrigin.Z - v0.Z;

            const f32 u = (tx * px + ty * py + tz * pz) * invDet;
            if (u < 0.0f || u > 1.0f) continue;

            const f32 qx = ty * e1z - tz * e1y;
            const f32 qy = tz * e1x - tx * e1z;
            const f32 qz = tx * e1y - ty * e1x;

            const f32 v = (dx * qx + dy * qy + dz * qz) * invDet;
            if (v < 0.0f || u + v > 1.0f) continue;

            const f32 frac = (e2x * qx + e2y * qy + e2z * qz) * invDet;
            if (frac >= minFraction && frac < bestFrac)
            {
                bestFrac = frac;
                hitAny = true;
            }
        }

        if (hitAny)
        {
            outHitFraction = bestFrac;
        }
        return hitAny;
    }

    const Animation::AnimationClip* GPUMesh::FindAnimationClip(std::string_view clipName) const noexcept
    {
        for (const auto& clip : m_animations)
        {
            if (clip.Name == clipName)
            {
                return &clip;
            }
        }
        return !m_animations.empty() ? &m_animations.front() : nullptr;
    }

    System::RHI::DescriptorAllocation GPUMesh::GetTextureSRV(i32 textureIndex) const noexcept
    {
        if (textureIndex < 0 || static_cast<std::size_t>(textureIndex) >= m_textures.size())
        {
            return {};
        }
        return m_textures[static_cast<std::size_t>(textureIndex)].SRV;
    }
} // namespace Engine::Rendering
