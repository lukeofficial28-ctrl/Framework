#include "Engine/Rendering/Passes/HexBarrierPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <cmath>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) HexBarrierFrameCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4   TimeParams;
        };

        struct alignas(16) HexBarrierInstanceGPU
        {
            DirectX::XMFLOAT4 Center;
            DirectX::XMFLOAT4 RightSpan;
            DirectX::XMFLOAT4 UpSpan;
            DirectX::XMFLOAT4 Color;
            DirectX::XMFLOAT4 Style;
        };
    } // namespace

    bool HexBarrierPass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "Surface" / "HexBarrier.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "Surface" / "HexBarrier.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("HexBarrierPass", "Failed to compile Surface/HexBarrier shaders.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParams[2]{};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        rootParams[1].Descriptor.ShaderRegister = 0;
        rootParams[1].Descriptor.RegisterSpace = 0;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 2;
        rsDesc.pParameters = rootParams;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

        System::RHI::ComPtr<ID3DBlob> serializedRS;
        System::RHI::ComPtr<ID3DBlob> errBlob;
        if (!ENGINE_DX_CHECK(::D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRS, &errBlob)))
        {
            return false;
        }
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateRootSignature(
                0, serializedRS->GetBufferPointer(), serializedRS->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature))))
        {
            return false;
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_rootSignature.Get();
        psoDesc.VS = vsBC.ToD3D12Bytecode();
        psoDesc.PS = psBC.ToD3D12Bytecode();

        auto& rtBlend = psoDesc.BlendState.RenderTarget[0];
        rtBlend.BlendEnable = TRUE;
        rtBlend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rtBlend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;

        psoDesc.DepthStencilState.DepthEnable = TRUE;
        psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = hdrFormat;
        psoDesc.DSVFormat = device.GetDepthBufferFormat();
        psoDesc.SampleDesc.Count = 1;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pso))))
        {
            return false;
        }

        ENGINE_LOG_INFO("HexBarrierPass", "Initialized Translucent Hexagonal Honeycomb Energy Barrier pass.");
        return true;
    }

    void HexBarrierPass::Shutdown()
    {
        m_panels.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void HexBarrierPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature || m_panels.empty())
        {
            return;
        }

        const f32 aspect = (device.GetHeight() > 0)
            ? (static_cast<f32>(device.GetWidth()) / static_cast<f32>(device.GetHeight()))
            : 1.777f;
        const DirectX::XMMATRIX viewProj = camera.GetViewProjectionMatrix(aspect).ToXMMatrix();

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetPipelineState(m_pso.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        std::vector<HexBarrierInstanceGPU> instances;
        instances.reserve(m_panels.size());
        for (const auto& p : m_panels)
        {
            const f32 fullW = 2.0f * std::sqrt(
                p.RightHalfSpan.X * p.RightHalfSpan.X +
                p.RightHalfSpan.Y * p.RightHalfSpan.Y +
                p.RightHalfSpan.Z * p.RightHalfSpan.Z);
            const f32 fullH = 2.0f * std::sqrt(
                p.UpHalfSpan.X * p.UpHalfSpan.X +
                p.UpHalfSpan.Y * p.UpHalfSpan.Y +
                p.UpHalfSpan.Z * p.UpHalfSpan.Z);

            HexBarrierInstanceGPU inst{};
            inst.Center    = { p.Center.X, p.Center.Y, p.Center.Z, 0.0f };
            inst.RightSpan = { p.RightHalfSpan.X, p.RightHalfSpan.Y, p.RightHalfSpan.Z, std::max(fullW, 0.5f) };
            inst.UpSpan    = { p.UpHalfSpan.X, p.UpHalfSpan.Y, p.UpHalfSpan.Z, std::max(fullH, 0.5f) };
            inst.Color     = { p.Color.X, p.Color.Y, p.Color.Z, p.Opacity };
            inst.Style     = { p.IsGateLock ? 1.0f : 0.0f, p.HexScale, p.GlowIntensity, 0.0f };
            instances.push_back(inst);
        }

        HexBarrierFrameCBData frameCb{};
        DirectX::XMStoreFloat4x4(&frameCb.ViewProj, viewProj);
        frameCb.TimeParams = { timeSec, 0.0f, 0.0f, 0.0f };

        const D3D12_GPU_VIRTUAL_ADDRESS frameAddr = device.GetConstantBufferRing().Upload(frameCb);
        const D3D12_GPU_VIRTUAL_ADDRESS instAddr = device.GetConstantBufferRing().UploadRaw(
            instances.data(),
            static_cast<u64>(instances.size()) * sizeof(HexBarrierInstanceGPU));

        cmdList->SetGraphicsRootConstantBufferView(0, frameAddr);
        cmdList->SetGraphicsRootShaderResourceView(1, instAddr);
        cmdList->DrawInstanced(6, static_cast<UINT>(instances.size()), 0, 0);
        ++outDrawCalls;
    }
} // namespace Engine::Rendering
