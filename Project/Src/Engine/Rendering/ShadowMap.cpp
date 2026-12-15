#include "Engine/Rendering/ShadowMap.h"
#include "System/Core/Logger.h"
#include "Engine/Rendering/Mesh.h"

#include <cmath>
#include <cstddef>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) ShadowFrameCBData
        {
            DirectX::XMFLOAT4X4 LightViewProj;
        };
    } // namespace

    void ShadowMap::TransitionState(ID3D12GraphicsCommandList* cmdList, D3D12_RESOURCE_STATES target)
    {
        if (!m_shadowMap || m_state == target)
        {
            return;
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_shadowMap.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = m_state;
        barrier.Transition.StateAfter = target;
        cmdList->ResourceBarrier(1, &barrier);
        m_state = target;
    }

    bool ShadowMap::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "Surface" / "ShadowDepth_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        const auto vsBytecode = device.GetShaderCompiler().CompileFromFile(vsReq);
        if (!vsBytecode.IsValid())
        {
            ENGINE_LOG_ERROR("ShadowMap", "Failed to compile ShadowDepth_VS.hlsl.");
            return false;
        }

        // 2048x2048 R32_TYPELESS -> D32_FLOAT DSV + R32_FLOAT SRV
        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        resDesc.Width = kShadowMapSize;
        resDesc.Height = kShadowMapSize;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        resDesc.SampleDesc.Count = 1;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        resDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE clearVal{};
        clearVal.Format = DXGI_FORMAT_D32_FLOAT;
        clearVal.DepthStencil.Depth = 1.0f;
        clearVal.DepthStencil.Stencil = 0;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &resDesc,
                D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                &clearVal,
                IID_PPV_ARGS(&m_shadowMap))))
        {
            return false;
        }
        m_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

        m_shadowDSV = device.GetDSVHeap().Allocate();
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device.GetDevice()->CreateDepthStencilView(m_shadowMap.Get(), &dsvDesc, m_shadowDSV.CPUHandle);

        m_shadowSRV = device.GetSRVHeap().Allocate();
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        device.GetDevice()->CreateShaderResourceView(m_shadowMap.Get(), &srvDesc, m_shadowSRV.CPUHandle);

        // Root Signature: b0 (ShadowFrameCB), b1 (PerObjectCB), b2 (BoneMatricesCB), t3 (InstanceData Root SRV)
        D3D12_ROOT_PARAMETER rootParams[4]{};
        for (UINT i = 0; i < 3; ++i)
        {
            rootParams[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
            rootParams[i].Descriptor.ShaderRegister = i;
            rootParams[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        }
        rootParams[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        rootParams[3].Descriptor.ShaderRegister = 3;
        rootParams[3].Descriptor.RegisterSpace = 0;
        rootParams[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 4;
        rsDesc.pParameters = rootParams;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        System::RHI::ComPtr<ID3DBlob> serializedRS;
        System::RHI::ComPtr<ID3DBlob> errBlob;
        if (!ENGINE_DX_CHECK(::D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRS, &errBlob)))
        {
            return false;
        }
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateRootSignature(
                0, serializedRS->GetBufferPointer(), serializedRS->GetBufferSize(), IID_PPV_ARGS(&m_shadowRootSig))))
        {
            return false;
        }

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] =
        {
            { "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(Rendering::Vertex3D, Position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(Rendering::Vertex3D, Normal)),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, static_cast<UINT>(offsetof(Rendering::Vertex3D, TexCoord)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",        0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(Rendering::Vertex3D, Color)),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, static_cast<UINT>(offsetof(Rendering::Vertex3D, Joints)),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(Rendering::Vertex3D, Weights)),  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_shadowRootSig.Get();
        psoDesc.VS = vsBytecode.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(_countof(inputLayout)) };
        psoDesc.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC raster{};
        raster.FillMode = D3D12_FILL_MODE_SOLID;
        raster.CullMode = D3D12_CULL_MODE_BACK;
        raster.FrontCounterClockwise = FALSE;
        raster.DepthBias = 1200;
        raster.DepthBiasClamp = 0.0f;
        raster.SlopeScaledDepthBias = 1.8f;
        raster.DepthClipEnable = TRUE;
        psoDesc.RasterizerState = raster;

        D3D12_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        psoDesc.DepthStencilState = depth;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 0;
        psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        psoDesc.SampleDesc.Count = 1;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_shadowPSO))))
        {
            return false;
        }

        ENGINE_LOG_INFO("ShadowMap", "ShadowMap initialized (2048x2048 D32_FLOAT PCF).");
        return true;
    }

    void ShadowMap::Shutdown(System::RHI::GraphicsDevice& device)
    {
        if (m_shadowDSV.IsValid())
        {
            device.GetDSVHeap().Free(m_shadowDSV);
            m_shadowDSV = {};
        }
        if (m_shadowSRV.IsValid())
        {
            device.GetSRVHeap().Free(m_shadowSRV);
            m_shadowSRV = {};
        }
        m_shadowMap.Reset();
        m_shadowPSO.Reset();
        m_shadowRootSig.Reset();
    }

    DirectX::XMMATRIX ShadowMap::ComputeLightViewProj(
        const System::Math::Vector3& lightDir,
        const System::Math::Vector3& focusPos) const noexcept
    {
        constexpr float kOrthoExtent = 34.0f;
        const DirectX::XMVECTOR dirNorm = DirectX::XMVector3Normalize(lightDir.ToXMVector());
        const DirectX::XMVECTOR rawFocus = DirectX::XMVectorSet(focusPos.X, focusPos.Y, focusPos.Z, 1.0f);
        const DirectX::XMVECTOR lightUp = (std::abs(lightDir.Y) > 0.98f)
            ? DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f)
            : DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

        // Snap shadow frustum center to texel grid in light-view space to eliminate shadow shimmering on camera/player motion
        const DirectX::XMVECTOR origin = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);
        const DirectX::XMMATRIX baseView = DirectX::XMMatrixLookAtLH(
            DirectX::XMVectorSubtract(origin, DirectX::XMVectorScale(dirNorm, 28.0f)), origin, lightUp);
        const DirectX::XMMATRIX baseViewInv = DirectX::XMMatrixInverse(nullptr, baseView);
        const DirectX::XMVECTOR focusLS = DirectX::XMVector3TransformCoord(rawFocus, baseView);
        const float worldUnitsPerTexel = kOrthoExtent / static_cast<float>(kShadowMapSize);
        const float snapX = std::floor(DirectX::XMVectorGetX(focusLS) / worldUnitsPerTexel) * worldUnitsPerTexel;
        const float snapY = std::floor(DirectX::XMVectorGetY(focusLS) / worldUnitsPerTexel) * worldUnitsPerTexel;
        const DirectX::XMVECTOR snappedLS = DirectX::XMVectorSet(snapX, snapY, DirectX::XMVectorGetZ(focusLS), 1.0f);
        const DirectX::XMVECTOR focusVec = DirectX::XMVector3TransformCoord(snappedLS, baseViewInv);

        const DirectX::XMVECTOR lightPos = DirectX::XMVectorSubtract(focusVec, DirectX::XMVectorScale(dirNorm, 28.0f));
        const DirectX::XMMATRIX lightView = DirectX::XMMatrixLookAtLH(lightPos, focusVec, lightUp);
        const DirectX::XMMATRIX lightProj = DirectX::XMMatrixOrthographicLH(kOrthoExtent, kOrthoExtent, 0.5f, 80.0f);
        return lightView * lightProj;
    }

    void ShadowMap::BeginPass(System::RHI::GraphicsDevice& device, DirectX::FXMMATRIX lightViewProj)
    {
        auto* cmdList = device.GetCommandList();
        TransitionState(cmdList, D3D12_RESOURCE_STATE_DEPTH_WRITE);

        cmdList->OMSetRenderTargets(0, nullptr, FALSE, &m_shadowDSV.CPUHandle);
        cmdList->ClearDepthStencilView(m_shadowDSV.CPUHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        D3D12_VIEWPORT shadowVP{ 0.0f, 0.0f, static_cast<float>(kShadowMapSize), static_cast<float>(kShadowMapSize), 0.0f, 1.0f };
        D3D12_RECT shadowScissor{ 0, 0, static_cast<LONG>(kShadowMapSize), static_cast<LONG>(kShadowMapSize) };
        cmdList->RSSetViewports(1, &shadowVP);
        cmdList->RSSetScissorRects(1, &shadowScissor);

        ShadowFrameCBData shadowFrameCB{};
        DirectX::XMStoreFloat4x4(&shadowFrameCB.LightViewProj, lightViewProj);

        cmdList->SetGraphicsRootSignature(m_shadowRootSig.Get());
        cmdList->SetPipelineState(m_shadowPSO.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(shadowFrameCB));
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    void ShadowMap::EndPass(System::RHI::GraphicsDevice& device)
    {
        TransitionState(device.GetCommandList(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
} // namespace Engine::Rendering
