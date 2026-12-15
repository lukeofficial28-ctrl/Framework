#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"

#include <filesystem>

namespace Engine::Rendering
{
    struct TitleCoreParams
    {
        System::Math::Vector3 PrimaryColor{ 1.00f, 0.58f, 0.16f };
        System::Math::Vector3 SecondaryColor{ 0.88f, 0.18f, 0.24f };
        System::Math::Vector3 CoreColor{ 1.00f, 0.92f, 0.72f };
        f32 TimeSec = 0.0f;
        f32 IntroProgress = 1.0f;
        f32 SettingsBlend = 0.0f;
        f32 WarpProgress = 0.0f;
        f32 MouseNormX = 0.5f;
        f32 MouseNormY = 0.5f;
        f32 HoverEnergy = 0.25f;
        f32 BloomPreview = 1.0f;
        f32 CoreCenterXNorm = 0.68f;
    };

    // Dedicated HDR fullscreen GPU pass for the 3D SDF Raymarched Title Scene.
    class TitleCorePass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Draw(
            System::RHI::GraphicsDevice& device,
            const TitleCoreParams& params,
            u32& outDrawCalls,
            f32 viewWidthOverride = 0.0f,
            f32 viewHeightOverride = 0.0f) const;
        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
    };
} // namespace Engine::Rendering
