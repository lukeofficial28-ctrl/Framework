#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Math.h"

#include <array>
#include <filesystem>
#include <vector>

namespace Engine::Rendering
{
    struct DebugLineVertex
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
    };

    class DebugPass final : public System::Core::NonCopyable
    {
    public:
        static constexpr u32 kMaxLineVertices = 131072;
        static constexpr u32 kMaxFillVertices = 65536;
        static constexpr u32 kMaxTotalVertices = kMaxLineVertices + kMaxFillVertices;

        bool Initialize(
            System::RHI::GraphicsDevice& device,
            const std::filesystem::path& shaderRoot,
            DXGI_FORMAT rtvFormat = DXGI_FORMAT_R16G16B16A16_FLOAT);
        void Shutdown();

        void BeginFrame();
        void SetVolumeFillEnabled(bool enabled) noexcept { m_fillEnabled = enabled; }
        [[nodiscard]] bool IsVolumeFillEnabled() const noexcept { return m_fillEnabled; }

        void DrawLine(
            const System::Math::Vector3& start,
            const System::Math::Vector3& end,
            const System::Math::Vector4& color,
            bool depthTested = false);

        void DrawTriangleFilled(
            const System::Math::Vector3& a,
            const System::Math::Vector3& b,
            const System::Math::Vector3& c,
            const System::Math::Vector4& color);

        void DrawSphere(
            const System::Math::Vector3& center,
            f32 radius,
            const System::Math::Vector4& color,
            u32 segments = 20,
            bool depthTested = false);

        void DrawCapsule(
            const System::Math::Vector3& center,
            const System::Math::Matrix4x4& orientationMatrix,
            f32 radius,
            f32 halfHeight,
            const System::Math::Vector4& color,
            u32 segments = 16,
            bool depthTested = false);

        void DrawOBB(
            const System::Math::Vector3& center,
            const System::Math::Vector3& halfExtents,
            const System::Math::Matrix4x4& orientationMatrix,
            const System::Math::Vector4& color,
            bool depthTested = false);

        void DrawFan(
            const System::Math::Vector3& origin,
            const System::Math::Matrix4x4& orientationMatrix,
            f32 radius,
            f32 angleDegrees,
            f32 height,
            const System::Math::Vector4& color,
            u32 segments = 16,
            bool depthTested = false);

        void DrawSkeleton(
            const Animation::Skeleton& skeleton,
            const std::vector<System::Math::Matrix4x4>& boneModelMatrices,
            const System::Math::Matrix4x4& entityWorldMatrix,
            const System::Math::Vector4& boneColor = { 0.25f, 0.95f, 0.45f, 1.0f },
            const System::Math::Vector4& jointColor = { 1.0f, 0.85f, 0.15f, 1.0f });

        void Render(
            System::RHI::GraphicsDevice& device,
            const System::Math::Matrix4x4& viewProjMatrix,
            u32& outDrawCalls);

    private:
        void PushVertexPair(
            const System::Math::Vector3& a,
            const System::Math::Vector3& b,
            const System::Math::Vector4& color,
            bool depthTested);
        void PushTriangle(
            const System::Math::Vector3& a,
            const System::Math::Vector3& b,
            const System::Math::Vector3& c,
            const System::Math::Vector4& color);
        void PushQuad(
            const System::Math::Vector3& a,
            const System::Math::Vector3& b,
            const System::Math::Vector3& c,
            const System::Math::Vector3& d,
            const System::Math::Vector4& color);

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_depthTestedPSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_overlayPSO;
        System::RHI::ComPtr<ID3D12PipelineState> m_fillOverlayPSO;

        std::array<System::RHI::ComPtr<ID3D12Resource>, System::RHI::kFrameCount> m_vertexBuffers;
        std::array<DebugLineVertex*, System::RHI::kFrameCount> m_mappedVertices{};

        std::vector<DebugLineVertex> m_depthVertices;
        std::vector<DebugLineVertex> m_overlayVertices;
        std::vector<DebugLineVertex> m_fillVertices;
        bool m_fillEnabled = true;
        bool m_initialized = false;
    };
} // namespace Engine::Rendering
