#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/SceneCamera.h"

#include <filesystem>

namespace Engine::Rendering
{
    struct VoxelVortexParams
    {
        bool Active = false;
        System::Math::Vector3 Center{ 0.0f, 2.5f, 0.0f };
        System::Math::Vector3 CoreColor{ 0.03f, 0.36f, 1.00f };
        System::Math::Vector3 MidColor{ 0.08f, 0.90f, 1.00f };
        System::Math::Vector3 OuterColor{ 0.78f, 0.96f, 1.00f };
        f32 TimeSec = 0.0f;
        f32 ExpandProgress = 1.0f;
        f32 Opacity = 1.0f;
        f32 BaseRadius = 3.2f;
        f32 CubeSize = 0.21f;
        f32 SpinSpeed = 0.58f;
        f32 GlowIntensity = 1.85f;
        u32 CubeCount = 768;
    };

    // Dedicated GPU-Instanced 3D Cube Vortex + Central Luminous Core Pass (MISSION CLEAR).
    class VoxelVortexPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            const VoxelVortexParams& params,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
    };
} // namespace Engine::Rendering
