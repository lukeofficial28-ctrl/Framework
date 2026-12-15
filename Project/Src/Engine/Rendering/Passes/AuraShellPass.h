#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <string>
#include <vector>

namespace Engine::Rendering
{
    struct AuraShellStyle
    {
        System::Math::Vector3 PrimaryColor{ 0.16f, 0.88f, 1.00f };
        System::Math::Vector3 SecondaryColor{ 1.00f, 0.85f, 0.34f };
        f32 Opacity = 0.90f;
        f32 ExtrudeWidth = 0.022f;
        f32 SweepProgress = -1.0f; // <0: full-body Fresnel aura; 0..1: rising height scan-wave
        f32 FlowSpeed = 3.2f;      // Plasma scroll speed along body height
        f32 GlowIntensity = 2.4f;
    };

    // Dedicated Skinned Full-Body Energy Shell Pass (Fresnel Plasma Shroud + Height Scan Sweep).
    class AuraShellPass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void ClearFrame() noexcept { m_submissions.clear(); }

        void SubmitEntity(const Scene::EntityRecord& entity, const AuraShellStyle& style);

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            MeshLibrary& meshLibrary,
            f32 timeSec,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct AuraSubmission
        {
            std::string MeshAssetPath;
            System::Math::Matrix4x4 WorldMatrix{};
            System::Math::Vector3 BasePosition{};
            std::vector<System::Math::Matrix4x4> BoneMatrices;
            AuraShellStyle Style{};
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<AuraSubmission> m_submissions;
    };
} // namespace Engine::Rendering
