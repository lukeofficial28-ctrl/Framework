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
    struct HexBarrierPanel
    {
        System::Math::Vector3 Center{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 RightHalfSpan{ 5.0f, 0.0f, 0.0f };
        System::Math::Vector3 UpHalfSpan{ 0.0f, 3.0f, 0.0f };
        System::Math::Vector3 Color{ 0.20f, 0.72f, 1.0f };
        f32 Opacity = 0.78f;
        bool IsGateLock = false;
        f32 HexScale = 0.95f;
        f32 GlowIntensity = 1.45f;
    };

    // Dedicated Translucent Hexagonal Honeycomb Energy Wall & Passage Gate Pass.
    class HexBarrierPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void ClearFrame() noexcept { m_panels.clear(); }
        void Submit(const HexBarrierPanel& panel) { m_panels.push_back(panel); }

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<HexBarrierPanel> m_panels;
    };
} // namespace Engine::Rendering
