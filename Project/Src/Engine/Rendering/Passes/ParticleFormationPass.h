#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/SceneCamera.h"

#include <DirectXMath.h>
#include <filesystem>
#include <vector>

namespace Engine::Rendering
{
    struct FormationCoreSubmission
    {
        System::Math::Vector3 Position{ 0.0f, 4.0f, 0.0f };
        f32 Scale = 1.05f;
        f32 SpinSpeed = 1.1f;
        System::Math::Vector3 BottomColor{ 0.03f, 0.09f, 0.34f };
        System::Math::Vector3 MidColor{ 0.08f, 0.62f, 0.96f };
        System::Math::Vector3 TopColor{ 0.68f, 0.96f, 1.00f };
        f32 GlowIntensity = 1.65f;
    };

    struct FormationCubeBatchSubmission
    {
        System::Math::Vector3 Origin{ 0.0f, 0.0f, 0.0f };
        std::vector<System::Math::Vector3> RelativePoints;
        System::Math::Vector3 ColorA{ 0.03f, 0.24f, 0.88f };
        System::Math::Vector3 ColorB{ 0.14f, 0.82f, 1.00f };
        System::Math::Vector3 ColorC{ 0.78f, 0.96f, 1.00f };
        f32 CubeSize = 0.20f;
        f32 GlowIntensity = 1.45f;
    };

    // Generic GPU-Instanced 3D Crystal Cube Swarm + Luminous Faceted Core Pass.
    // Driven purely by entity components / data (zero boss-specific logic).
    class ParticleFormationPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void ClearFrame() noexcept;
        void ClearPersistentEffects() noexcept { m_disintegrations.clear(); }

        void SubmitCore(const FormationCoreSubmission& core) { m_cores.push_back(core); }
        void SubmitCubeBatch(const FormationCubeBatchSubmission& batch);

        // Generic 3D cube disintegration explosion burst (reusable by any entity death/shatter)
        void SpawnCubeDisintegration(
            const System::Math::Vector3& center,
            f32 radius,
            f32 durationSec,
            const System::Math::Vector3& colorA,
            const System::Math::Vector3& colorB,
            const System::Math::Vector3& colorC);

        void Update(f32 deltaTimeSec) noexcept;

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct DisintegrationBurst
        {
            System::Math::Vector3 Center{};
            f32 Radius = 2.0f;
            f32 Age = 0.0f;
            f32 Duration = 1.5f;
            System::Math::Vector3 ColorA{};
            System::Math::Vector3 ColorB{};
            System::Math::Vector3 ColorC{};
            struct Shard
            {
                System::Math::Vector3 Pos;
                System::Math::Vector3 Vel;
                f32 Scale;
            };
            std::vector<Shard> Shards;
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;

        std::vector<FormationCoreSubmission> m_cores;
        std::vector<FormationCubeBatchSubmission> m_batches;
        std::vector<DisintegrationBurst> m_disintegrations;
        mutable std::vector<DirectX::XMFLOAT4> m_scratchPoints;
    };
} // namespace Engine::Rendering
