#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/SceneCamera.h"

#include <filesystem>
#include <vector>

namespace Engine::Rendering
{
    // Dedicated 3D Dimensional Reality-Tear Slash Pass (Obsidian Void Core + Chromatic HDR Plasma Edges).
    class SpatialRiftPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Clear() noexcept { m_rifts.clear(); }

        void SpawnRift(
            const System::Math::Vector3& centerPos,
            const System::Math::Vector3& slashDir,
            f32 length,
            f32 width,
            f32 durationSec,
            const System::Math::Vector3& primaryColor,
            const System::Math::Vector3& secondaryColor,
            f32 glowIntensity = 2.9f,
            f32 curveAmount = 0.14f);

        void Update(f32 deltaTimeSec) noexcept;

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct RiftInstance
        {
            System::Math::Vector3 Center{};
            System::Math::Vector3 SlashDir{ 1.0f, 0.35f, 0.0f };
            f32 Length = 4.2f;
            f32 Width = 0.85f;
            f32 Age = 0.0f;
            f32 Duration = 0.45f;
            System::Math::Vector3 PrimaryColor{ 0.18f, 0.90f, 1.00f };
            System::Math::Vector3 SecondaryColor{ 1.00f, 0.80f, 0.28f };
            f32 GlowIntensity = 2.9f;
            f32 CurveAmount = 0.14f;
            f32 Seed = 0.0f;
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<RiftInstance> m_rifts;
        u32 m_seedCounter = 1u;
    };
} // namespace Engine::Rendering
