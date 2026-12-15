#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Animation/Skeleton.h"
#include "System/Core/Logger.h"
#include "System/Core/Profiler.h"
#include "Engine/Rendering/Mesh.h"

#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <unordered_map>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) PerFrameCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4X4 LightViewProj;
            DirectX::XMFLOAT4 CameraPos;
            DirectX::XMFLOAT4 LightDirection;
            DirectX::XMFLOAT4 LightColor;
            DirectX::XMFLOAT4 AmbientSkyColor;
            DirectX::XMFLOAT4 AmbientGroundColor;
            DirectX::XMFLOAT4 ShadowParams; // x: texelSize, y: bias, z: shadowStrength, w: enabled
            DirectX::XMFLOAT4 PointLightMeta;
            std::array<DirectX::XMFLOAT4, 8> PointLightPosRadius;
            std::array<DirectX::XMFLOAT4, 8> PointLightColorIntensity;
        };

        struct alignas(16) PerObjectCBData
        {
            DirectX::XMFLOAT4X4 World;
            DirectX::XMFLOAT4X4 WorldInvTranspose;
            DirectX::XMFLOAT4 BaseColor;
            DirectX::XMFLOAT4 MaterialParams;   // x: metallic, y: roughness, z: hasSkinning, w: hasBaseColorTex
            DirectX::XMFLOAT4 EmissiveColor;    // rgb: uniform hit-flash, w: hasEmissiveTex
            DirectX::XMFLOAT4 EmissiveTint;     // rgb: emissive map tint, w: emissive map intensity
            DirectX::XMFLOAT4 WeatheringParams; // x: strength (0..1), y: slabSize, z: puddleStrength, w: crackStrength
        };

        struct alignas(16) BoneMatricesCBData
        {
            std::array<DirectX::XMFLOAT4X4, Animation::kMaxBones> BoneMatrices;
        };

        struct alignas(16) GridCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4X4 InvViewProj;
            DirectX::XMFLOAT4 CameraPos;
            DirectX::XMFLOAT4 GridParams;
        };

        struct alignas(16) InstanceDataGPU
        {
            DirectX::XMFLOAT4X4 World;
            DirectX::XMFLOAT4X4 WorldInvTranspose;
        };

        struct FrustumPlanes
        {
            std::array<DirectX::XMFLOAT4, 6> Planes{};
        };

        // DirectXMath row-vector clip coordinates (v * M) with DX12 depth range [0, w]
        FrustumPlanes ExtractFrustumPlanes(DirectX::FXMMATRIX viewProj) noexcept
        {
            DirectX::XMFLOAT4X4 m{};
            DirectX::XMStoreFloat4x4(&m, viewProj);

            auto makeNormPlane = [](f32 a, f32 b, f32 c, f32 d) noexcept -> DirectX::XMFLOAT4
            {
                const f32 len = std::sqrt(a * a + b * b + c * c);
                if (len > 1e-6f)
                {
                    const f32 inv = 1.0f / len;
                    return { a * inv, b * inv, c * inv, d * inv };
                }
                return { 0.0f, 1.0f, 0.0f, 1e6f };
            };

            FrustumPlanes fp{};
            // Left:   w + x >= 0
            fp.Planes[0] = makeNormPlane(m._14 + m._11, m._24 + m._21, m._34 + m._31, m._44 + m._41);
            // Right:  w - x >= 0
            fp.Planes[1] = makeNormPlane(m._14 - m._11, m._24 - m._21, m._34 - m._31, m._44 - m._41);
            // Bottom: w + y >= 0
            fp.Planes[2] = makeNormPlane(m._14 + m._12, m._24 + m._22, m._34 + m._32, m._44 + m._42);
            // Top:    w - y >= 0
            fp.Planes[3] = makeNormPlane(m._14 - m._12, m._24 - m._22, m._34 - m._32, m._44 - m._42);
            // Near:   z >= 0 (DirectX NDC)
            fp.Planes[4] = makeNormPlane(m._13,         m._23,         m._33,         m._43);
            // Far:    w - z >= 0
            fp.Planes[5] = makeNormPlane(m._14 - m._13, m._24 - m._23, m._34 - m._33, m._44 - m._43);
            return fp;
        }

        void ComputeWorldAABB(
            const System::Math::Vector3& localMin,
            const System::Math::Vector3& localMax,
            DirectX::FXMMATRIX worldMat,
            System::Math::Vector3& outCenter,
            System::Math::Vector3& outHalfExtents) noexcept
        {
            const DirectX::XMVECTOR lc = DirectX::XMVectorSet(
                (localMin.X + localMax.X) * 0.5f,
                (localMin.Y + localMax.Y) * 0.5f,
                (localMin.Z + localMax.Z) * 0.5f,
                1.0f);
            const f32 ex = std::max(0.05f, (localMax.X - localMin.X) * 0.5f);
            const f32 ey = std::max(0.05f, (localMax.Y - localMin.Y) * 0.5f);
            const f32 ez = std::max(0.05f, (localMax.Z - localMin.Z) * 0.5f);

            DirectX::XMFLOAT3 wc{};
            DirectX::XMStoreFloat3(&wc, DirectX::XMVector3TransformCoord(lc, worldMat));
            outCenter = { wc.x, wc.y, wc.z };

            DirectX::XMFLOAT4X4 m{};
            DirectX::XMStoreFloat4x4(&m, worldMat);
            outHalfExtents = {
                std::abs(m._11) * ex + std::abs(m._21) * ey + std::abs(m._31) * ez,
                std::abs(m._12) * ex + std::abs(m._22) * ey + std::abs(m._32) * ez,
                std::abs(m._13) * ex + std::abs(m._23) * ey + std::abs(m._33) * ez
            };
        }

        [[nodiscard]] bool IsAABBInsideFrustum(
            const FrustumPlanes& frustum,
            const System::Math::Vector3& center,
            const System::Math::Vector3& halfExtents) noexcept
        {
            for (const auto& p : frustum.Planes)
            {
                const f32 dist = p.x * center.X + p.y * center.Y + p.z * center.Z + p.w;
                const f32 r = std::abs(p.x) * halfExtents.X +
                              std::abs(p.y) * halfExtents.Y +
                              std::abs(p.z) * halfExtents.Z;
                if (dist + r < 0.0f)
                {
                    return false;
                }
            }
            return true;
        }

        DirectX::XMFLOAT4X4 StoreForHLSL(DirectX::FXMMATRIX m) noexcept
        {
            DirectX::XMFLOAT4X4 out{};
            DirectX::XMStoreFloat4x4(&out, m);
            return out;
        }
    } // namespace

    void RenderPipeline::AddTransientPointLight(
        const System::Math::Vector3& position,
        f32 radius,
        const System::Math::Vector3& color,
        f32 intensity,
        f32 durationSec) noexcept
    {
        if (m_transientLights.size() >= 6u)
        {
            m_transientLights.erase(m_transientLights.begin());
        }
        const f32 safeDur = std::max(0.05f, durationSec);
        m_transientLights.push_back({ position, std::max(1.5f, radius), color, std::max(0.2f, intensity), safeDur, safeDur });
    }

    void RenderPipeline::UpdateTransientLights(f32 deltaTimeSec) noexcept
    {
        const f32 safeDt = std::max(0.0f, deltaTimeSec);
        for (auto& l : m_transientLights)
        {
            l.RemainingSec -= safeDt;
        }
        m_transientLights.erase(
            std::remove_if(m_transientLights.begin(), m_transientLights.end(),
                [](const TransientPointLight& l) { return l.RemainingSec <= 0.0f; }),
            m_transientLights.end());
    }

    void RenderPipeline::RenderTitleFastPath(
        System::RHI::GraphicsDevice& device,
        const D3D12_VIEWPORT* customOutVP,
        const OverlayRenderCallback& overlayCallback)
    {
        auto* cmdList = device.GetCommandList();
        const f32 titleClear[4] = { 0.01f, 0.012f, 0.022f, 1.0f };
        m_postProcess.BeginHDRScenePass(device, titleClear);
        m_titleCorePass.Draw(
            device,
            m_titleCoreParams,
            m_lastStats.DrawCalls,
            customOutVP ? customOutVP->Width : 0.0f,
            customOutVP ? customOutVP->Height : 0.0f);
        m_postProcess.EndHDRAndCompositeToBackBuffer(device, m_lastStats.DrawCalls, customOutVP);

        if (overlayCallback)
        {
            ID3D12DescriptorHeap* titleHeaps[] = { device.GetSRVHeap().GetNative() };
            cmdList->SetDescriptorHeaps(1, titleHeaps);
            overlayCallback(cmdList);
        }
        device.EndFrame();
    }

    void RenderPipeline::GatherFrameLighting(
        const Scene::World& world,
        const SceneCamera& camera,
        FrameLightingData& outLighting)
    {
        outLighting = {};
        m_pointLightScratch.clear();

        const auto camFwd = camera.GetForward();
        for (const auto& entity : world.GetEntities())
        {
            if (entity.Active && entity.DirectionalLight.Enabled)
            {
                if (entity.DirectionalLight.IsPointLight)
                {
                    const f32 dx = entity.Transform.Position.X - camera.Position.X;
                    const f32 dy = entity.Transform.Position.Y - camera.Position.Y;
                    const f32 dz = entity.Transform.Position.Z - camera.Position.Z;
                    const f32 distSq = dx * dx + dy * dy + dz * dz;
                    const f32 radius = std::max(0.5f, entity.DirectionalLight.Radius);
                    const f32 dist = std::sqrt(std::max(distSq, 1e-4f));
                    const f32 fwdDot = (dx * camFwd.X + dy * camFwd.Y + dz * camFwd.Z) / dist;
                    const f32 dirPenalty = (fwdDot < -0.15f) ? 2.4f : (1.15f - 0.35f * std::max(0.0f, fwdDot));
                    const f32 score = (dist / radius) * dirPenalty;
                    m_pointLightScratch.push_back({
                        score,
                        { entity.Transform.Position.X, entity.Transform.Position.Y, entity.Transform.Position.Z, radius },
                        { entity.DirectionalLight.Color.X, entity.DirectionalLight.Color.Y, entity.DirectionalLight.Color.Z, entity.DirectionalLight.Intensity }
                    });
                }
                else
                {
                    outLighting.LightDir = entity.Transform.GetForward();
                    outLighting.LightColor = entity.DirectionalLight.Color;
                    outLighting.LightIntensity = entity.DirectionalLight.Intensity;
                }
            }
            if (entity.Active && entity.Name == "PlayerCharacter")
            {
                outLighting.ShadowFocus = entity.Transform.Position;
            }
            if (entity.Active && entity.EnemyAI.Enabled && entity.EnemyAI.ParticleFormationEnabled && entity.Combat.IsAlive())
            {
                const System::Math::Vector3 glowPos = entity.Combat.WeakPointActive ? entity.Combat.WeakPointPosition : entity.Transform.Position;
                const System::Math::Vector3 glowCol = entity.Combat.WeakPointActive
                    ? System::Math::Vector3{ 0.16f, 0.92f, 1.00f }
                    : (entity.Combat.IsEnraged ? System::Math::Vector3{ 1.00f, 0.24f, 0.22f } : System::Math::Vector3{ 0.24f, 0.72f, 1.00f });
                m_pointLightScratch.push_back({
                    -4.0f,
                    { glowPos.X, glowPos.Y + 0.6f, glowPos.Z, entity.Combat.WeakPointActive ? 11.0f : 14.0f },
                    { glowCol.X, glowCol.Y, glowCol.Z, entity.Combat.WeakPointActive ? 7.5f : 5.2f }
                });
            }
        }

        // Inject transient combat flash point lights with top priority so wet GGX surfaces light up on impact
        for (const auto& tl : m_transientLights)
        {
            const f32 fade = std::clamp(tl.RemainingSec / std::max(0.01f, tl.DurationSec), 0.0f, 1.0f);
            const f32 curIntensity = tl.Intensity * (fade * fade);
            if (curIntensity > 0.05f)
            {
                m_pointLightScratch.push_back({
                    -10.0f + (1.0f - fade),
                    { tl.Position.X, tl.Position.Y + 0.35f, tl.Position.Z, tl.Radius },
                    { tl.Color.X, tl.Color.Y, tl.Color.Z, curIntensity }
                });
            }
        }

        if (m_pointLightScratch.size() > 8u)
        {
            std::partial_sort(
                m_pointLightScratch.begin(),
                m_pointLightScratch.begin() + 8,
                m_pointLightScratch.end(),
                [](const PointLightCandidate& a, const PointLightCandidate& b) { return a.Score < b.Score; });
        }
        outLighting.PointLightCount = static_cast<u32>(std::min<std::size_t>(m_pointLightScratch.size(), 8u));
        for (u32 i = 0; i < outLighting.PointLightCount; ++i)
        {
            outLighting.PointPosRadius[i] = m_pointLightScratch[i].PosRadius;
            outLighting.PointColorIntensity[i] = m_pointLightScratch[i].ColorIntensity;
        }
    }

    void RenderPipeline::CollectVisibleDraws(
        System::RHI::GraphicsDevice& device,
        const Scene::World& world,
        const SceneCamera& camera,
        f32 totalTimeSec,
        DirectX::FXMMATRIX viewProjMat,
        DirectX::FXMMATRIX lightViewProjMat,
        const DirectX::XMFLOAT4X4& identityF,
        D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr)
    {
        const FrustumPlanes cameraFrustum = ExtractFrustumPlanes(viewProjMat);
        const FrustumPlanes shadowFrustum = ExtractFrustumPlanes(lightViewProjMat);

        m_preparedDrawsScratch.clear();
        if (m_preparedDrawsScratch.capacity() < world.GetEntities().size())
        {
            m_preparedDrawsScratch.reserve(world.GetEntities().size());
        }

        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.MeshRenderer.Enabled || entity.MeshRenderer.MeshAssetPath.empty())
            {
                continue;
            }
            const GPUMesh* gpuMesh = m_meshLibrary.GetOrLoad(entity.MeshRenderer.MeshAssetPath);
            if (!gpuMesh || !gpuMesh->IsValid())
            {
                continue;
            }

            DirectX::XMMATRIX worldMat = entity.Transform.WorldMatrix.ToXMMatrix();
            if (entity.Combat.HitStopTimer > 0.001f &&
                entity.Combat.Team == Scene::CombatTeam::Enemy &&
                !entity.Combat.IsDead)
            {
                const f32 vibPhase = totalTimeSec * 165.0f + static_cast<f32>(entity.Id.Index) * 1.7f;
                const f32 vibDecay = std::clamp(entity.Combat.HitStopTimer / 0.10f, 0.25f, 1.0f);
                const f32 amp = 0.036f * vibDecay;
                const auto camR = camera.GetRight();
                const f32 s = std::sin(vibPhase) * amp;
                const f32 c = std::cos(vibPhase * 1.37f) * (amp * 0.45f);
                worldMat = worldMat * DirectX::XMMatrixTranslation(camR.X * s, c * 0.35f, camR.Z * s);
            }

            System::Math::Vector3 worldCenter{};
            System::Math::Vector3 worldHalfExtents{};
            ComputeWorldAABB(gpuMesh->GetBoundsMin(), gpuMesh->GetBoundsMax(), worldMat, worldCenter, worldHalfExtents);

            const bool visibleInCamera = IsAABBInsideFrustum(cameraFrustum, worldCenter, worldHalfExtents);
            const bool visibleInShadow = entity.MeshRenderer.CastShadow &&
                                         IsAABBInsideFrustum(shadowFrustum, worldCenter, worldHalfExtents);

            if (!visibleInCamera)
            {
                ++m_lastStats.CulledEntities;
            }
            if (!visibleInCamera && !visibleInShadow)
            {
                continue;
            }

            const bool useSkinning = entity.Animator.Enabled &&
                                     entity.Animator.HasEvaluatedPose() &&
                                     gpuMesh->GetSkeleton().HasBones();
            D3D12_GPU_VIRTUAL_ADDRESS boneCBAddr = identityBoneCBAddr;
            if (useSkinning)
            {
                BoneMatricesCBData boneData{};
                boneData.BoneMatrices.fill(identityF);
                const auto& skinMats = entity.Animator.GetSkinningMatrices();
                const std::size_t boneCount = std::min<std::size_t>(skinMats.size(), Animation::kMaxBones);
                for (std::size_t b = 0; b < boneCount; ++b)
                {
                    boneData.BoneMatrices[b] = skinMats[b].M;
                }
                boneCBAddr = device.GetConstantBufferRing().Upload(boneData);

                if (m_showBones && visibleInCamera)
                {
                    m_debugPass.DrawSkeleton(
                        gpuMesh->GetSkeleton(),
                        entity.Animator.GetBoneModelMatrices(),
                        entity.Transform.WorldMatrix);
                }
            }

            DirectX::XMVECTOR det{};
            const DirectX::XMMATRIX invWorld = DirectX::XMMatrixInverse(&det, worldMat);
            const DirectX::XMMATRIX worldInvTranspose = DirectX::XMMatrixTranspose(invWorld);

            m_preparedDrawsScratch.push_back({
                &entity,
                gpuMesh,
                boneCBAddr,
                StoreForHLSL(worldMat),
                StoreForHLSL(worldInvTranspose),
                useSkinning,
                visibleInCamera,
                visibleInShadow
            });
        }
    }

    void RenderPipeline::ExecuteShadowPass(
        System::RHI::GraphicsDevice& device,
        DirectX::FXMMATRIX lightViewProjMat,
        const DirectX::XMFLOAT4X4& identityF,
        D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr,
        D3D12_GPU_VIRTUAL_ADDRESS dummyInstanceSRVAddr)
    {
        if (!m_shadowsEnabled || !m_shadowMap.IsReady())
        {
            return;
        }
        ENGINE_PROFILE_SCOPE("RenderPipeline::ShadowMapPass");

        auto* cmdList = device.GetCommandList();
        m_shadowMap.BeginPass(device, lightViewProjMat);

        std::unordered_map<const GPUMesh*, std::vector<InstanceDataGPU>> staticShadowBatches;
        for (const auto& item : m_preparedDrawsScratch)
        {
            if (item.VisibleInShadow && !item.UseSkinning)
            {
                staticShadowBatches[item.Mesh].push_back({ item.WorldF, item.WorldInvTransF });
            }
        }

        for (const auto& [mesh, instances] : staticShadowBatches)
        {
            if (instances.empty())
            {
                continue;
            }
            const D3D12_GPU_VIRTUAL_ADDRESS instAddr = device.GetConstantBufferRing().UploadRaw(
                instances.data(),
                static_cast<u64>(instances.size()) * sizeof(InstanceDataGPU));

            PerObjectCBData objCb{};
            objCb.World = identityF;
            objCb.WorldInvTranspose = identityF;
            objCb.BaseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
            objCb.MaterialParams = { 0.0f, 0.0f, -1.0f, 0.0f };
            objCb.EmissiveColor = { 0.0f, 0.0f, 0.0f, 0.0f };

            cmdList->SetGraphicsRootConstantBufferView(1, device.GetConstantBufferRing().Upload(objCb));
            cmdList->SetGraphicsRootConstantBufferView(2, identityBoneCBAddr);
            cmdList->SetGraphicsRootShaderResourceView(3, instAddr);
            cmdList->IASetVertexBuffers(0, 1, &mesh->GetVertexBufferView());
            cmdList->IASetIndexBuffer(&mesh->GetIndexBufferView());
            cmdList->DrawIndexedInstanced(mesh->GetIndexCount(), static_cast<UINT>(instances.size()), 0, 0, 0);
            ++m_lastStats.DrawCalls;
        }

        for (const auto& item : m_preparedDrawsScratch)
        {
            if (!item.VisibleInShadow || !item.UseSkinning)
            {
                continue;
            }
            PerObjectCBData objCb{};
            objCb.World = item.WorldF;
            objCb.WorldInvTranspose = identityF;
            objCb.BaseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
            objCb.MaterialParams = { 0.0f, 0.0f, 1.0f, 0.0f };
            objCb.EmissiveColor = { 0.0f, 0.0f, 0.0f, 0.0f };

            cmdList->SetGraphicsRootConstantBufferView(1, device.GetConstantBufferRing().Upload(objCb));
            cmdList->SetGraphicsRootConstantBufferView(2, item.BoneCBAddr);
            cmdList->SetGraphicsRootShaderResourceView(3, dummyInstanceSRVAddr);
            cmdList->IASetVertexBuffers(0, 1, &item.Mesh->GetVertexBufferView());
            cmdList->IASetIndexBuffer(&item.Mesh->GetIndexBufferView());
            cmdList->DrawIndexedInstanced(item.Mesh->GetIndexCount(), 1, 0, 0, 0);
            ++m_lastStats.DrawCalls;
        }

        m_shadowMap.EndPass(device);
    }

    void RenderPipeline::ExecuteOpaqueGeometryPass(
        System::RHI::GraphicsDevice& device,
        const Scene::World& world,
        const SceneCamera& camera,
        f32 totalTimeSec,
        DirectX::FXMMATRIX viewProjMat,
        DirectX::FXMMATRIX lightViewProjMat,
        const FrameLightingData& lighting,
        const DirectX::XMFLOAT4X4& identityF,
        D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr,
        D3D12_GPU_VIRTUAL_ADDRESS dummyInstanceSRVAddr)
    {
        if (!m_standard3DPSO || !m_standard3DRootSig)
        {
            return;
        }
        ENGINE_PROFILE_SCOPE("RenderPipeline::OpaqueMeshesHDR");

        auto* cmdList = device.GetCommandList();
        const auto& env = world.GetEnvironment();

        PerFrameCBData frameCb{};
        frameCb.ViewProj = StoreForHLSL(viewProjMat);
        frameCb.LightViewProj = StoreForHLSL(lightViewProjMat);
        frameCb.CameraPos = { camera.Position.X, camera.Position.Y, camera.Position.Z, totalTimeSec };
        frameCb.LightDirection = { lighting.LightDir.X, lighting.LightDir.Y, lighting.LightDir.Z, lighting.LightIntensity };
        frameCb.LightColor = { lighting.LightColor.X, lighting.LightColor.Y, lighting.LightColor.Z, 1.0f };
        frameCb.AmbientSkyColor = { env.AmbientSkyColor.X, env.AmbientSkyColor.Y, env.AmbientSkyColor.Z, 1.0f };
        frameCb.AmbientGroundColor = { env.AmbientGroundColor.X, env.AmbientGroundColor.Y, env.AmbientGroundColor.Z, 1.0f };
        frameCb.ShadowParams = {
            1.0f / static_cast<f32>(kShadowMapSize),
            0.0008f,
            0.72f,
            m_shadowsEnabled ? 1.0f : 0.0f
        };
        frameCb.PointLightMeta = { static_cast<f32>(lighting.PointLightCount), 0.0f, 0.0f, 0.0f };
        frameCb.PointLightPosRadius = lighting.PointPosRadius;
        frameCb.PointLightColorIntensity = lighting.PointColorIntensity;

        const D3D12_GPU_VIRTUAL_ADDRESS frameCbAddr = device.GetConstantBufferRing().Upload(frameCb);
        const auto defaultWhiteSRV = m_meshLibrary.GetDefaultWhiteTextureSRV();
        const auto defaultBlackSRV = m_meshLibrary.GetDefaultBlackTextureSRV();

        cmdList->SetGraphicsRootSignature(m_standard3DRootSig.Get());
        cmdList->SetPipelineState(m_standard3DPSO.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, frameCbAddr);
        cmdList->SetGraphicsRootDescriptorTable(3, m_shadowMap.GetSRVGPUHandle());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        struct StaticBatch
        {
            const GPUMesh* Mesh = nullptr;
            const Scene::MeshRendererComponent* MatSample = nullptr;
            std::vector<InstanceDataGPU> Instances;
        };
        std::vector<StaticBatch> staticBatches;
        staticBatches.reserve(16);

        auto approxEq = [](f32 a, f32 b) noexcept { return std::abs(a - b) < 1e-4f; };
        auto matMatches = [&](const Scene::MeshRendererComponent& a, const Scene::MeshRendererComponent& b) noexcept
        {
            return approxEq(a.BaseColor.X, b.BaseColor.X) &&
                   approxEq(a.BaseColor.Y, b.BaseColor.Y) &&
                   approxEq(a.BaseColor.Z, b.BaseColor.Z) &&
                   approxEq(a.BaseColor.W, b.BaseColor.W) &&
                   approxEq(a.Metallic, b.Metallic) &&
                   approxEq(a.Roughness, b.Roughness) &&
                   approxEq(a.EmissiveColor.X, b.EmissiveColor.X) &&
                   approxEq(a.EmissiveColor.Y, b.EmissiveColor.Y) &&
                   approxEq(a.EmissiveColor.Z, b.EmissiveColor.Z) &&
                   approxEq(a.EmissiveTint.X, b.EmissiveTint.X) &&
                   approxEq(a.EmissiveTint.Y, b.EmissiveTint.Y) &&
                   approxEq(a.EmissiveTint.Z, b.EmissiveTint.Z) &&
                   approxEq(a.EmissiveMapIntensity, b.EmissiveMapIntensity) &&
                   approxEq(a.SurfaceWeathering, b.SurfaceWeathering);
        };

        m_skinnedDrawsScratch.clear();
        for (const auto& item : m_preparedDrawsScratch)
        {
            if (!item.VisibleInCamera)
            {
                continue;
            }
            ++m_lastStats.RenderedEntities;

            if (item.UseSkinning)
            {
                m_skinnedDrawsScratch.push_back(&item);
                continue;
            }

            StaticBatch* targetBatch = nullptr;
            for (auto& batch : staticBatches)
            {
                if (batch.Mesh == item.Mesh && matMatches(*batch.MatSample, item.Entity->MeshRenderer))
                {
                    targetBatch = &batch;
                    break;
                }
            }
            if (!targetBatch)
            {
                staticBatches.push_back({ item.Mesh, &item.Entity->MeshRenderer, {} });
                targetBatch = &staticBatches.back();
            }
            targetBatch->Instances.push_back({ item.WorldF, item.WorldInvTransF });
        }

        const GPUMesh* boundMesh = nullptr;
        D3D12_GPU_DESCRIPTOR_HANDLE boundBaseSRV{ 0 };
        D3D12_GPU_DESCRIPTOR_HANDLE boundEmissiveSRV{ 0 };

        auto bindMeshIfNeeded = [&](const GPUMesh* mesh)
        {
            if (boundMesh != mesh)
            {
                cmdList->IASetVertexBuffers(0, 1, &mesh->GetVertexBufferView());
                cmdList->IASetIndexBuffer(&mesh->GetIndexBufferView());
                boundMesh = mesh;
            }
        };

        auto bindSubMeshTextures = [&](const GPUMesh* mesh, const SubMesh& subMesh, bool& outHasTex, bool& outHasEmTex)
        {
            const auto texSRV = mesh->GetTextureSRV(subMesh.BaseColorTextureIndex);
            outHasTex = texSRV.IsValid();
            const D3D12_GPU_DESCRIPTOR_HANDLE baseHandle = outHasTex ? texSRV.GPUHandle : defaultWhiteSRV.GPUHandle;
            if (boundBaseSRV.ptr != baseHandle.ptr)
            {
                cmdList->SetGraphicsRootDescriptorTable(4, baseHandle);
                boundBaseSRV = baseHandle;
            }

            const auto emSRV = mesh->GetTextureSRV(subMesh.EmissiveTextureIndex);
            outHasEmTex = emSRV.IsValid();
            const D3D12_GPU_DESCRIPTOR_HANDLE emHandle = outHasEmTex ? emSRV.GPUHandle : defaultBlackSRV.GPUHandle;
            if (boundEmissiveSRV.ptr != emHandle.ptr)
            {
                cmdList->SetGraphicsRootDescriptorTable(5, emHandle);
                boundEmissiveSRV = emHandle;
            }
        };

        // 2A. Draw Hardware GPU-Instanced Static Batches
        cmdList->SetGraphicsRootConstantBufferView(2, identityBoneCBAddr);
        for (const auto& batch : staticBatches)
        {
            if (batch.Instances.empty())
            {
                continue;
            }
            ++m_lastStats.InstancedBatches;
            const auto& mr = *batch.MatSample;
            const UINT instCount = static_cast<UINT>(batch.Instances.size());
            const D3D12_GPU_VIRTUAL_ADDRESS instAddr = device.GetConstantBufferRing().UploadRaw(
                batch.Instances.data(),
                static_cast<u64>(batch.Instances.size()) * sizeof(InstanceDataGPU));

            cmdList->SetGraphicsRootShaderResourceView(6, instAddr);
            bindMeshIfNeeded(batch.Mesh);

            for (const auto& subMesh : batch.Mesh->GetSubMeshes())
            {
                bool hasTex = false;
                bool hasEmTex = false;
                bindSubMeshTextures(batch.Mesh, subMesh, hasTex, hasEmTex);

                PerObjectCBData objCb{};
                objCb.World = identityF;
                objCb.WorldInvTranspose = identityF;
                objCb.BaseColor = {
                    mr.BaseColor.X * subMesh.BaseColor.X,
                    mr.BaseColor.Y * subMesh.BaseColor.Y,
                    mr.BaseColor.Z * subMesh.BaseColor.Z,
                    mr.BaseColor.W * subMesh.BaseColor.W
                };
                objCb.MaterialParams = { mr.Metallic, mr.Roughness, -1.0f, hasTex ? 1.0f : 0.0f };
                objCb.EmissiveColor = {
                    mr.EmissiveColor.X + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.X),
                    mr.EmissiveColor.Y + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.Y),
                    mr.EmissiveColor.Z + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.Z),
                    hasEmTex ? 1.0f : 0.0f
                };
                objCb.EmissiveTint = { mr.EmissiveTint.X, mr.EmissiveTint.Y, mr.EmissiveTint.Z, mr.EmissiveMapIntensity };
                objCb.WeatheringParams = { mr.SurfaceWeathering, 3.4f, 0.85f, 1.0f };

                cmdList->SetGraphicsRootConstantBufferView(1, device.GetConstantBufferRing().Upload(objCb));
                cmdList->DrawIndexedInstanced(subMesh.IndexCount, instCount, subMesh.IndexOffset, 0, 0);

                ++m_lastStats.DrawCalls;
                m_lastStats.Triangles += (subMesh.IndexCount / 3) * instCount;
            }
        }

        // 2B. Draw Skinned Characters (sorted by mesh for VB/IB reuse)
        std::sort(m_skinnedDrawsScratch.begin(), m_skinnedDrawsScratch.end(),
            [](const PreparedEntityDraw* a, const PreparedEntityDraw* b) { return a->Mesh < b->Mesh; });
        cmdList->SetGraphicsRootShaderResourceView(6, dummyInstanceSRVAddr);

        for (const auto* itemPtr : m_skinnedDrawsScratch)
        {
            const auto& item = *itemPtr;
            const auto& entity = *item.Entity;

            cmdList->SetGraphicsRootConstantBufferView(2, item.BoneCBAddr);
            bindMeshIfNeeded(item.Mesh);

            for (const auto& subMesh : item.Mesh->GetSubMeshes())
            {
                bool hasTex = false;
                bool hasEmTex = false;
                bindSubMeshTextures(item.Mesh, subMesh, hasTex, hasEmTex);

                PerObjectCBData objCb{};
                objCb.World = item.WorldF;
                objCb.WorldInvTranspose = item.WorldInvTransF;
                objCb.BaseColor = {
                    entity.MeshRenderer.BaseColor.X * subMesh.BaseColor.X,
                    entity.MeshRenderer.BaseColor.Y * subMesh.BaseColor.Y,
                    entity.MeshRenderer.BaseColor.Z * subMesh.BaseColor.Z,
                    entity.MeshRenderer.BaseColor.W * subMesh.BaseColor.W
                };
                objCb.MaterialParams = { entity.MeshRenderer.Metallic, entity.MeshRenderer.Roughness, 1.0f, hasTex ? 1.0f : 0.0f };
                objCb.EmissiveColor = {
                    entity.MeshRenderer.EmissiveColor.X + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.X),
                    entity.MeshRenderer.EmissiveColor.Y + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.Y),
                    entity.MeshRenderer.EmissiveColor.Z + (hasEmTex ? 0.0f : subMesh.EmissiveFactor.Z),
                    hasEmTex ? 1.0f : 0.0f
                };
                objCb.EmissiveTint = {
                    entity.MeshRenderer.EmissiveTint.X,
                    entity.MeshRenderer.EmissiveTint.Y,
                    entity.MeshRenderer.EmissiveTint.Z,
                    entity.MeshRenderer.EmissiveMapIntensity
                };

                cmdList->SetGraphicsRootConstantBufferView(1, device.GetConstantBufferRing().Upload(objCb));
                cmdList->DrawIndexedInstanced(subMesh.IndexCount, 1, subMesh.IndexOffset, 0, 0);

                ++m_lastStats.DrawCalls;
                m_lastStats.Triangles += subMesh.IndexCount / 3;
            }
        }
    }

    void RenderPipeline::ExecuteAtmosphereAndVFXPasses(
        System::RHI::GraphicsDevice& device,
        const Scene::World& world,
        const SceneCamera& frameCam,
        const System::Math::Matrix4x4& viewProj,
        DirectX::FXMMATRIX viewProjMat,
        const FrameLightingData& lighting,
        f32 totalTimeSec)
    {
        auto* cmdList = device.GetCommandList();
        const auto& env = world.GetEnvironment();

        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::OutlinePass");
            m_outlinePass.Render(device, world, frameCam, m_meshLibrary, m_lastStats.DrawCalls);
        }

        if (m_skyDomePass.IsReady())
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::SkyDomePass");
            const System::Math::Vector3 skyZenith{
                std::clamp(env.ClearColor.X * 0.55f, 0.012f, 0.22f),
                std::clamp(env.ClearColor.Y * 0.65f, 0.018f, 0.26f),
                std::clamp(env.ClearColor.Z * 0.95f, 0.035f, 0.38f)
            };
            const System::Math::Vector3 skyHorizon{
                std::clamp(env.ClearColor.X * 0.78f + 0.015f, 0.045f, 0.28f),
                std::clamp(env.ClearColor.Y * 0.78f + 0.018f, 0.055f, 0.30f),
                std::clamp(env.ClearColor.Z * 0.85f + 0.025f, 0.085f, 0.36f)
            };
            const System::Math::Vector3 horizonGlow{
                std::clamp(lighting.LightColor.X * 0.45f + env.AmbientSkyColor.X * 0.28f, 0.08f, 0.75f),
                std::clamp(lighting.LightColor.Y * 0.36f + env.AmbientSkyColor.Y * 0.24f, 0.06f, 0.55f),
                std::clamp(lighting.LightColor.Z * 0.38f + env.AmbientSkyColor.Z * 0.34f, 0.08f, 0.65f)
            };
            m_skyDomePass.Render(device, frameCam, lighting.LightDir, skyZenith, skyHorizon, horizonGlow, totalTimeSec, m_lastStats.DrawCalls);
        }

        if (m_showGrid && m_gridPSO && m_gridRootSig)
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::InfiniteGrid");
            DirectX::XMVECTOR det{};
            const DirectX::XMMATRIX invViewProj = DirectX::XMMatrixInverse(&det, viewProjMat);

            GridCBData gridCb{};
            gridCb.ViewProj = StoreForHLSL(viewProjMat);
            gridCb.InvViewProj = StoreForHLSL(invViewProj);
            gridCb.CameraPos = { frameCam.Position.X, frameCam.Position.Y, frameCam.Position.Z, 1.0f };
            gridCb.GridParams = { 1.0f, 10.0f, 80.0f, 0.0f };

            cmdList->SetGraphicsRootSignature(m_gridRootSig.Get());
            cmdList->SetPipelineState(m_gridPSO.Get());
            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(gridCb));
            cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            cmdList->DrawInstanced(6, 1, 0, 0);
            ++m_lastStats.DrawCalls;
        }

        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::HoloRingPass");
            m_holoRingPass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::GroundFissurePass");
            m_groundFissurePass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::HexBarrierPass");
            m_hexBarrierPass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::ParticleFormationPass");
            m_particleFormationPass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
            m_particleFormationPass.ClearFrame();
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::GhostTrailPass");
            m_ghostTrailPass.Render(device, frameCam, m_meshLibrary, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::AuraShellPass");
            m_auraShellPass.Render(device, frameCam, m_meshLibrary, totalTimeSec, m_lastStats.DrawCalls);
            m_auraShellPass.ClearFrame();
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::WeaponTrail");
            m_trailPass.Render(device, viewProj, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::ArcBoltPass");
            m_arcBoltPass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::SpatialRiftPass");
            m_spatialRiftPass.Render(device, frameCam, totalTimeSec, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::ParticleVFX");
            m_postProcess.BindHDRRenderTarget(device, false);
            device.TransitionDepthToShaderResource();
            m_particlePass.Render(device, frameCam, viewProj, totalTimeSec, m_lastStats.DrawCalls);
            device.TransitionDepthToWrite();
            m_postProcess.BindHDRRenderTarget(device, true);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::VoxelVortexPass");
            m_voxelVortexPass.Render(device, frameCam, m_voxelVortexParams, m_lastStats.DrawCalls);
        }
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::DebugPass");
            m_debugPass.Render(device, viewProj, m_lastStats.DrawCalls);
        }
    }

    void RenderPipeline::ExecutePostProcessAndOverlay(
        System::RHI::GraphicsDevice& device,
        const D3D12_VIEWPORT* customOutVP,
        const OverlayRenderCallback& overlayCallback)
    {
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::HDRPostProcessBloom");
            m_postProcess.EndHDRAndCompositeToBackBuffer(device, m_lastStats.DrawCalls, customOutVP);
        }

        if (m_resultOverlayParams.Active)
        {
            ENGINE_PROFILE_SCOPE("RenderPipeline::ResultOverlayPass");
            m_resultOverlayPass.Render(device, m_resultOverlayParams, m_lastStats.DrawCalls, customOutVP);
        }

        if (overlayCallback)
        {
            auto* cmdList = device.GetCommandList();
            ID3D12DescriptorHeap* srvHeaps[] = { device.GetSRVHeap().GetNative() };
            cmdList->SetDescriptorHeaps(1, srvHeaps);
            overlayCallback(cmdList);
        }
    }

    void RenderPipeline::RenderFrame(
        System::RHI::GraphicsDevice& device,
        const Scene::World& world,
        const SceneCamera& camera,
        f32 totalTimeSec,
        const OverlayRenderCallback& overlayCallback)
    {
        ENGINE_PROFILE_SCOPE("RenderPipeline::RenderFrame");

        m_lastStats = {};
        device.BeginFrame();

        const D3D12_VIEWPORT* customOutVP = m_hasViewportRect ? &m_viewportRect : nullptr;

        if (m_titleModeActive && m_titleCorePass.IsReady())
        {
            RenderTitleFastPath(device, customOutVP, overlayCallback);
            return;
        }

        const auto& env = world.GetEnvironment();
        const f32 clearColor[4] = { env.ClearColor.X, env.ClearColor.Y, env.ClearColor.Z, env.ClearColor.W };

        const f32 aspect = customOutVP
            ? (customOutVP->Width / customOutVP->Height)
            : ((device.GetHeight() > 0)
                ? (static_cast<f32>(device.GetWidth()) / static_cast<f32>(device.GetHeight()))
                : 1.777f);
        SceneCamera frameCam = camera;
        frameCam.AspectOverride = customOutVP ? aspect : 0.0f;
        const System::Math::Matrix4x4 viewProj = frameCam.GetViewProjectionMatrix(aspect);
        const DirectX::XMMATRIX viewProjMat = viewProj.ToXMMatrix();

        FrameLightingData lighting{};
        GatherFrameLighting(world, camera, lighting);
        const DirectX::XMMATRIX lightViewProjMat = m_shadowMap.ComputeLightViewProj(lighting.LightDir, lighting.ShadowFocus);

        BoneMatricesCBData identityBones{};
        const DirectX::XMFLOAT4X4 identityF = StoreForHLSL(DirectX::XMMatrixIdentity());
        identityBones.BoneMatrices.fill(identityF);
        const D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr = device.GetConstantBufferRing().Upload(identityBones);

        InstanceDataGPU dummyInstance{ identityF, identityF };
        const D3D12_GPU_VIRTUAL_ADDRESS dummyInstanceSRVAddr = device.GetConstantBufferRing().Upload(dummyInstance);

        CollectVisibleDraws(device, world, camera, totalTimeSec, viewProjMat, lightViewProjMat, identityF, identityBoneCBAddr);
        ExecuteShadowPass(device, lightViewProjMat, identityF, identityBoneCBAddr, dummyInstanceSRVAddr);

        m_postProcess.BeginHDRScenePass(device, clearColor);
        ID3D12DescriptorHeap* srvHeaps[] = { device.GetSRVHeap().GetNative() };
        device.GetCommandList()->SetDescriptorHeaps(1, srvHeaps);

        ExecuteOpaqueGeometryPass(
            device, world, camera, totalTimeSec, viewProjMat, lightViewProjMat,
            lighting, identityF, identityBoneCBAddr, dummyInstanceSRVAddr);
        ExecuteAtmosphereAndVFXPasses(device, world, frameCam, viewProj, viewProjMat, lighting, totalTimeSec);
        ExecutePostProcessAndOverlay(device, customOutVP, overlayCallback);

        device.EndFrame();
    }
} // namespace Engine::Rendering