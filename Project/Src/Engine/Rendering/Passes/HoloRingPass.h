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
    enum class HoloRingMode : u8
    {
        LockOn = 0,
        IntroCircle = 1,
        DangerTelegraph = 2
    };

    struct HoloRingInstance
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        f32 Radius = 1.6f;
        System::Math::Vector3 Color{ 1.0f, 0.42f, 0.18f };
        f32 Opacity = 0.95f;
        HoloRingMode Mode = HoloRingMode::LockOn;
        f32 Progress = 0.0f;
        f32 GlowIntensity = 1.85f;
    };

    // Dedicated Ground Hologram Ring Pass (Lock-On Ring / Intro Circle / AoE Telegraph).
    class HoloRingPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void ClearFrame() noexcept { m_rings.clear(); }
        void Submit(const HoloRingInstance& ring) { m_rings.push_back(ring); }

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<HoloRingInstance> m_rings;
    };
} // namespace Engine::Rendering
