#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Math.h"

#include <array>
#include <deque>
#include <filesystem>
#include <vector>

namespace Engine::Rendering
{
    struct TrailVertex
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector2 UV{ 0.0f, 0.0f };
        System::Math::Vector4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
    };

    class TrailPass final : public System::Core::NonCopyable
    {
    public:
        static constexpr u32 kMaxTrailVertices = 32768;
        static constexpr u32 kSplineSubdivisions = 5;

        bool Initialize(
            System::RHI::GraphicsDevice& device,
            const std::filesystem::path& shaderRoot,
            DXGI_FORMAT rtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT);
        void Shutdown();

        // Appends a blade slice (SwordBase -> SwordTip) to the active ribbon trail.
        void AddSample(
            const System::Math::Vector3& swordBaseWS,
            const System::Math::Vector3& swordTipWS,
            const System::Math::Vector4& color,
            f32 emissiveIntensity = 3.0f,
            f32 widthScale = 1.0f,
            f32 sampleLifetimeSec = 0.24f);

        // Detaches current active trail so next swing starts a clean new ribbon while old one fades out.
        void EndCurrentTrail();

        void Clear();
        void Update(f32 deltaTimeSec);
        void Render(
            System::RHI::GraphicsDevice& device,
            const System::Math::Matrix4x4& viewProjMatrix,
            f32 totalTimeSec,
            u32& outDrawCalls);

    private:
        struct TrailSlice
        {
            System::Math::Vector3 BasePos{ 0.0f, 0.0f, 0.0f };
            System::Math::Vector3 TipPos{ 0.0f, 0.0f, 0.0f };
            System::Math::Vector4 Color{ 0.3f, 0.85f, 1.0f, 1.0f };
            f32 Emissive = 3.0f;
            f32 Age = 0.0f;
            f32 Lifetime = 0.24f;
        };

        struct TrailRibbon
        {
            std::deque<TrailSlice> Slices;
            bool Active = true;
        };

        static System::Math::Vector3 CatmullRom(
            const System::Math::Vector3& p0,
            const System::Math::Vector3& p1,
            const System::Math::Vector3& p2,
            const System::Math::Vector3& p3,
            f32 t) noexcept;

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_trailPSO;

        std::array<System::RHI::ComPtr<ID3D12Resource>, System::RHI::kFrameCount> m_vertexBuffers;
        std::array<TrailVertex*, System::RHI::kFrameCount> m_mappedVertices{};

        std::vector<TrailRibbon> m_ribbons;
        std::vector<TrailVertex> m_cpuVertices;
        bool m_initialized = false;
    };
} // namespace Engine::Rendering
