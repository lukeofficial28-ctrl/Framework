#pragma once

#include "System/Core/BuildConfig.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/PostProcessPipeline.h"
#include "Engine/Rendering/ShadowMap.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/AuraShellPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/GhostTrailPass.h"
#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "Engine/Rendering/Passes/HexBarrierPass.h"
#include "Engine/Rendering/Passes/HoloRingPass.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/Passes/OutlinePass.h"
#include "Engine/Rendering/Passes/ParticleFormationPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Rendering/Passes/ResultOverlayPass.h"
#include "Engine/Rendering/Passes/SkyDomePass.h"
#include "Engine/Rendering/Passes/SpatialRiftPass.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Rendering/VFXPassSet.h"
#include "Engine/Rendering/Passes/TitleCorePass.h"
#include "Engine/Rendering/Passes/TrailPass.h"
#include "Engine/Rendering/Passes/VoxelVortexPass.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <functional>

namespace Engine::Rendering
{
    struct RenderStats
    {
        u32 DrawCalls = 0;
        u32 Triangles = 0;
        u32 RenderedEntities = 0;
        u32 CulledEntities = 0;
        u32 InstancedBatches = 0;
    };

    class RenderPipeline final : public System::Core::NonCopyable
    {
    public:
        static constexpr u32 kShadowMapSize = 2048;

        using OverlayRenderCallback = std::function<void(ID3D12GraphicsCommandList*)>;

        bool Initialize(
            System::RHI::GraphicsDevice& device,
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& shaderRoot);
        void Shutdown(System::RHI::GraphicsDevice& device);
        void OnResize(System::RHI::GraphicsDevice& device, u32 width, u32 height);

        void RenderFrame(
            System::RHI::GraphicsDevice& device,
            const Scene::World& world,
            const SceneCamera& camera,
            f32 totalTimeSec,
            const OverlayRenderCallback& overlayCallback);

        [[nodiscard]] MeshLibrary& GetMeshLibrary() noexcept { return m_meshLibrary; }
        [[nodiscard]] DebugPass& GetDebugPass() noexcept { return m_debugPass; }
        [[nodiscard]] ParticlePass& GetParticlePass() noexcept { return m_particlePass; }
        [[nodiscard]] TrailPass& GetTrailPass() noexcept { return m_trailPass; }
        [[nodiscard]] HexBarrierPass& GetHexBarrierPass() noexcept { return m_hexBarrierPass; }
        [[nodiscard]] HoloRingPass& GetHoloRingPass() noexcept { return m_holoRingPass; }
        [[nodiscard]] GhostTrailPass& GetGhostTrailPass() noexcept { return m_ghostTrailPass; }
        [[nodiscard]] ArcBoltPass& GetArcBoltPass() noexcept { return m_arcBoltPass; }
        [[nodiscard]] ParticleFormationPass& GetParticleFormationPass() noexcept { return m_particleFormationPass; }
        [[nodiscard]] GroundFissurePass& GetGroundFissurePass() noexcept { return m_groundFissurePass; }
        [[nodiscard]] SpatialRiftPass& GetSpatialRiftPass() noexcept { return m_spatialRiftPass; }
        [[nodiscard]] AuraShellPass& GetAuraShellPass() noexcept { return m_auraShellPass; }
        [[nodiscard]] VFXPassSet GetVFXPasses() noexcept
        {
            return {
                &m_particlePass,
                &m_trailPass,
                &m_debugPass,
                &m_holoRingPass,
                &m_ghostTrailPass,
                &m_arcBoltPass,
                &m_groundFissurePass,
                &m_spatialRiftPass,
                &m_auraShellPass,
                &m_hexBarrierPass,
                &m_particleFormationPass
            };
        }
        [[nodiscard]] PostProcessSystem& GetPostProcess() noexcept { return m_postProcess; }
        [[nodiscard]] const RenderStats& GetLastFrameStats() const noexcept { return m_lastStats; }

        void SetTitleCoreMode(bool active, const TitleCoreParams& params = {}) noexcept
        {
            m_titleModeActive = active;
            m_titleCoreParams = params;
        }
        void SetVoxelVortex(const VoxelVortexParams& params) noexcept { m_voxelVortexParams = params; }
        void SetResultOverlay(const ResultOverlayParams& params) noexcept { m_resultOverlayParams = params; }

        // Dynamic combat flash point lights (briefly illuminates wet GGX floor & walls on hits/explosions)
        void AddTransientPointLight(
            const System::Math::Vector3& position,
            f32 radius,
            const System::Math::Vector3& color,
            f32 intensity,
            f32 durationSec = 0.18f) noexcept;
        void UpdateTransientLights(f32 deltaTimeSec) noexcept;

        // Optional output viewport rect (window-relative pixels) used when Editor panels are docked
        void SetViewportRect(f32 x, f32 y, f32 width, f32 height) noexcept
        {
            m_viewportRect = { x, y, width, height, 0.0f, 1.0f };
            m_hasViewportRect = (width > 32.0f && height > 32.0f);
        }
        void ClearViewportRect() noexcept { m_hasViewportRect = false; }

        void SetShowGrid(bool show) noexcept { m_showGrid = show; }
        [[nodiscard]] bool IsGridVisible() const noexcept { return m_showGrid; }
        void SetShowBones(bool show) noexcept { m_showBones = show; }
        [[nodiscard]] bool AreBonesVisible() const noexcept { return m_showBones; }
        void SetShadowsEnabled(bool enabled) noexcept { m_shadowsEnabled = enabled; }
        [[nodiscard]] bool AreShadowsEnabled() const noexcept { return m_shadowsEnabled; }
        [[nodiscard]] bool IsPipelineReady() const noexcept { return m_standard3DPSO != nullptr; }

    private:
        struct FrameLightingData
        {
            System::Math::Vector3 LightDir{ 0.45f, -0.78f, 0.43f };
            System::Math::Vector3 LightColor{ 1.0f, 0.96f, 0.90f };
            f32 LightIntensity = 2.4f;
            System::Math::Vector3 ShadowFocus{ 0.0f, 0.0f, 0.0f };
            std::array<DirectX::XMFLOAT4, 8> PointPosRadius{};
            std::array<DirectX::XMFLOAT4, 8> PointColorIntensity{};
            u32 PointLightCount = 0;
        };

        struct PointLightCandidate
        {
            f32 Score = 0.0f;
            DirectX::XMFLOAT4 PosRadius{};
            DirectX::XMFLOAT4 ColorIntensity{};
        };

        struct PreparedEntityDraw
        {
            const Scene::EntityRecord* Entity = nullptr;
            const GPUMesh* Mesh = nullptr;
            D3D12_GPU_VIRTUAL_ADDRESS BoneCBAddr = 0;
            DirectX::XMFLOAT4X4 WorldF{};
            DirectX::XMFLOAT4X4 WorldInvTransF{};
            bool UseSkinning = false;
            bool VisibleInCamera = false;
            bool VisibleInShadow = false;
        };

        bool CreateStandard3DPipeline(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot);
        bool CreateInfiniteGridPipeline(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot);

        void RenderTitleFastPath(
            System::RHI::GraphicsDevice& device,
            const D3D12_VIEWPORT* customOutVP,
            const OverlayRenderCallback& overlayCallback);
        void GatherFrameLighting(
            const Scene::World& world,
            const SceneCamera& camera,
            FrameLightingData& outLighting);
        void CollectVisibleDraws(
            System::RHI::GraphicsDevice& device,
            const Scene::World& world,
            const SceneCamera& camera,
            f32 totalTimeSec,
            DirectX::FXMMATRIX viewProjMat,
            DirectX::FXMMATRIX lightViewProjMat,
            const DirectX::XMFLOAT4X4& identityF,
            D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr);
        void ExecuteShadowPass(
            System::RHI::GraphicsDevice& device,
            DirectX::FXMMATRIX lightViewProjMat,
            const DirectX::XMFLOAT4X4& identityF,
            D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr,
            D3D12_GPU_VIRTUAL_ADDRESS dummyInstanceSRVAddr);
        void ExecuteOpaqueGeometryPass(
            System::RHI::GraphicsDevice& device,
            const Scene::World& world,
            const SceneCamera& camera,
            f32 totalTimeSec,
            DirectX::FXMMATRIX viewProjMat,
            DirectX::FXMMATRIX lightViewProjMat,
            const FrameLightingData& lighting,
            const DirectX::XMFLOAT4X4& identityF,
            D3D12_GPU_VIRTUAL_ADDRESS identityBoneCBAddr,
            D3D12_GPU_VIRTUAL_ADDRESS dummyInstanceSRVAddr);
        void ExecuteAtmosphereAndVFXPasses(
            System::RHI::GraphicsDevice& device,
            const Scene::World& world,
            const SceneCamera& frameCam,
            const System::Math::Matrix4x4& viewProj,
            DirectX::FXMMATRIX viewProjMat,
            const FrameLightingData& lighting,
            f32 totalTimeSec);
        void ExecutePostProcessAndOverlay(
            System::RHI::GraphicsDevice& device,
            const D3D12_VIEWPORT* customOutVP,
            const OverlayRenderCallback& overlayCallback);

        // Reusable per-frame scratch buffers to minimize heap allocations
        std::vector<PointLightCandidate> m_pointLightScratch;
        std::vector<PreparedEntityDraw> m_preparedDrawsScratch;
        std::vector<const PreparedEntityDraw*> m_skinnedDrawsScratch;

        // Standard 3D HDR Pass
        System::RHI::ComPtr<ID3D12RootSignature> m_standard3DRootSig;
        System::RHI::ComPtr<ID3D12PipelineState> m_standard3DPSO;

        // Infinite Grid Pass
        System::RHI::ComPtr<ID3D12RootSignature> m_gridRootSig;
        System::RHI::ComPtr<ID3D12PipelineState> m_gridPSO;

        ShadowMap m_shadowMap;
        MeshLibrary m_meshLibrary;
        DebugPass m_debugPass;
        ParticlePass m_particlePass;
        TrailPass m_trailPass;
        OutlinePass m_outlinePass;
        HexBarrierPass m_hexBarrierPass;
        HoloRingPass m_holoRingPass;
        GhostTrailPass m_ghostTrailPass;
        ArcBoltPass m_arcBoltPass;
        ParticleFormationPass m_particleFormationPass;
        GroundFissurePass m_groundFissurePass;
        SpatialRiftPass m_spatialRiftPass;
        AuraShellPass m_auraShellPass;
        VoxelVortexPass m_voxelVortexPass;
        SkyDomePass m_skyDomePass;
        TitleCorePass m_titleCorePass;
        ResultOverlayPass m_resultOverlayPass;
        PostProcessSystem m_postProcess;

        bool m_titleModeActive = false;
        TitleCoreParams m_titleCoreParams{};
        VoxelVortexParams m_voxelVortexParams{};
        ResultOverlayParams m_resultOverlayParams{};
        RenderStats m_lastStats{};
        bool m_showGrid = true;
        bool m_showBones = true;
        bool m_shadowsEnabled = true;
        D3D12_VIEWPORT m_viewportRect{};
        bool m_hasViewportRect = false;

        struct TransientPointLight
        {
            System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
            f32 Radius = 6.0f;
            System::Math::Vector3 Color{ 0.3f, 0.85f, 1.0f };
            f32 Intensity = 6.0f;
            f32 RemainingSec = 0.0f;
            f32 DurationSec = 0.18f;
        };
        std::vector<TransientPointLight> m_transientLights;
    };
} // namespace Engine::Rendering
