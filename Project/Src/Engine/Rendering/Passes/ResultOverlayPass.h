#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"

#include <filesystem>

namespace Engine::Rendering
{
    struct ResultOverlayParams
    {
        bool Active = false;
        bool IsGameOver = false;
        System::Math::Vector3 PrimaryColor{ 0.26f, 0.88f, 1.00f };
        System::Math::Vector3 RankColor{ 0.28f, 0.92f, 1.00f };
        f32 OverallAlpha = 1.0f;
        f32 BannerCenterY = 0.48f;
        f32 LetterboxFrac = 0.085f;
        f32 BannerAlpha = 1.0f;
        f32 TelemetryAlpha = 0.0f;
        f32 RankStampProgress = 0.0f;
        f32 HexCenterX = 0.855f;
        f32 TimeSec = 0.0f;
    };

    // Dedicated GPU Shader Pass for MISSION CLEAR & SIGNAL LOST Cinematic Overlays.
    class ResultOverlayPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT backBufferFormat);
        void Shutdown();

        void Render(
            System::RHI::GraphicsDevice& device,
            const ResultOverlayParams& params,
            u32& outDrawCalls,
            const D3D12_VIEWPORT* outputViewport = nullptr) const;
        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
    };
} // namespace Engine::Rendering
