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
    // Generic Ground-Projected Molten / Astral Fissure Crater Decal Pass.
    class GroundFissurePass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Clear() noexcept { m_fissures.clear(); }

        void SpawnFissure(
            const System::Math::Vector3& groundPos,
            f32 radius,
            f32 durationSec,
            const System::Math::Vector3& coreColor,
            const System::Math::Vector3& hotColor,
            f32 glowIntensity = 2.6f);

        void Update(f32 deltaTimeSec) noexcept;

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct FissureInstance
        {
            System::Math::Vector3 Position{};
            f32 Radius = 4.0f;
            f32 Age = 0.0f;
            f32 Duration = 2.4f;
            System::Math::Vector3 CoreColor{ 1.0f, 0.08f, 0.05f };
            System::Math::Vector3 HotColor{ 1.0f, 0.78f, 0.25f };
            f32 Seed = 0.0f;
            f32 GlowIntensity = 2.6f;
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<FissureInstance> m_fissures;
        u32 m_seedCounter = 1u;
    };
} // namespace Engine::Rendering
