#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <filesystem>

namespace Engine::Rendering
{
    // Dedicated Inverted-Hull Skinned Neon Outline Render Pass.
    class OutlinePass final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat);
        void Shutdown();

        void Render(
            System::RHI::GraphicsDevice& device,
            const Scene::World& world,
            const SceneCamera& camera,
            MeshLibrary& meshLibrary,
            u32& outDrawCalls) const;

        [[nodiscard]] bool IsReady() const noexcept { return m_pso != nullptr; }

    private:
        System::RHI::ComPtr<ID3D12RootSignature> m_rootSignature;
        System::RHI::ComPtr<ID3D12PipelineState> m_pso;
    };
} // namespace Engine::Rendering
