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
    // Dedicated Electric Lightning Bolt VFX Pass (ULT Flash-Dash / Explosion / Flash Counter).
    class ArcBoltPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();
        void Clear() noexcept { m_bolts.clear(); }

        void SpawnBolt(
            const System::Math::Vector3& startPos,
            const System::Math::Vector3& endPos,
            const System::Math::Vector3& color,
            f32 halfWidth = 0.55f,
            f32 lifetimeSec = 0.24f);

        void Update(f32 deltaTimeSec) noexcept;

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct BoltItem
        {
            System::Math::Vector3 StartPos{};
            System::Math::Vector3 EndPos{};
            System::Math::Vector3 Color{ 0.35f, 0.85f, 1.0f };
            f32 HalfWidth = 0.55f;
            f32 Age = 0.0f;
            f32 Lifetime = 0.24f;
            f32 Seed = 1.0f;
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<BoltItem> m_bolts;
        f32 m_seedCounter = 1.0f;
    };
} // namespace Engine::Rendering
