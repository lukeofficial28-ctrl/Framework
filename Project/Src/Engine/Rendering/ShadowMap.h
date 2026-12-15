#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Math.h"

#include <DirectXMath.h>
#include <filesystem>

namespace Engine::Rendering
{
    class ShadowMap final : public System::Core::NonCopyable
    {
    public:
        static constexpr u32 kShadowMapSize = 2048;

        bool Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot);
        void Shutdown(System::RHI::GraphicsDevice& device);

        [[nodiscard]] bool IsReady() const noexcept
        {
            return m_shadowPSO != nullptr && m_shadowRootSig != nullptr && m_shadowMap != nullptr;
        }

        [[nodiscard]] DirectX::XMMATRIX ComputeLightViewProj(
            const System::Math::Vector3& lightDir,
            const System::Math::Vector3& focusPos) const noexcept;

        void BeginPass(System::RHI::GraphicsDevice& device, DirectX::FXMMATRIX lightViewProj);
        void EndPass(System::RHI::GraphicsDevice& device);

        [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GetSRVGPUHandle() const noexcept
        {
            return m_shadowSRV.GPUHandle;
        }

    private:
        void TransitionState(ID3D12GraphicsCommandList* cmdList, D3D12_RESOURCE_STATES target);

        System::RHI::ComPtr<ID3D12RootSignature> m_shadowRootSig;
        System::RHI::ComPtr<ID3D12PipelineState> m_shadowPSO;
        System::RHI::ComPtr<ID3D12Resource> m_shadowMap;
        System::RHI::DescriptorAllocation m_shadowDSV{};
        System::RHI::DescriptorAllocation m_shadowSRV{};
        D3D12_RESOURCE_STATES m_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    };
} // namespace Engine::Rendering
