#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/SceneCamera.h"

#include <filesystem>

namespace Engine::Rendering
{
    // Procedural Atmospheric HDR SkyDome Pass (fullscreen triangle at z = 1.0, depth-tested against opaque world).
    class SkyDomePass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(
            System::RHI::GraphicsDevice& device,
            const std::filesystem::path& shaderRoot,
            DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            const System::Math::Vector3& lightDirection,
            const System::Math::Vector3& skyZenithColor,
            const System::Math::Vector3& skyHorizonColor,
            const System::Math::Vector3& horizonGlowColor,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSig;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
    };
} // namespace Engine::Rendering
