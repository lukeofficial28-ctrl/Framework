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

#include <array>
#include <filesystem>
#include <string>
#include <vector>

namespace Engine::Rendering
{
    // Dedicated Skinned Afterimage Ghost Pass (Dash / Just Dodge / ULT Flash-Dash).
    class GhostTrailPass final : public System::Core::NonCopyable
    {
    public:
        static constexpr std::size_t kMaxGhosts = 12;

        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();
        void Clear() noexcept { m_ghosts.clear(); }

        void CaptureEntity(
            const Scene::EntityRecord& entity,
            const System::Math::Vector3& tintColor,
            f32 lifetimeSec = 0.34f);

        void Update(f32 deltaTimeSec) noexcept;

        void Render(
            System::RHI::GraphicsDevice& device,
            const SceneCamera& camera,
            MeshLibrary& meshLibrary,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        struct GhostSnapshot
        {
            std::string MeshAssetPath;
            System::Math::Matrix4x4 WorldMatrix{};
            std::vector<System::Math::Matrix4x4> BoneMatrices;
            System::Math::Vector3 TintColor{ 0.14f, 0.85f, 1.0f };
            f32 Age = 0.0f;
            f32 Lifetime = 0.34f;
        };

        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
        std::vector<GhostSnapshot> m_ghosts;
    };
} // namespace Engine::Rendering
