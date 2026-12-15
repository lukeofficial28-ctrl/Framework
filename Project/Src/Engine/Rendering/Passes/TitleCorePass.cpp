#include "Engine/Rendering/Passes/TitleCorePass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) TitleCoreCBData
        {
            DirectX::XMFLOAT4 PrimaryColor;
            DirectX::XMFLOAT4 SecondaryColor;
            DirectX::XMFLOAT4 CoreColor;
            DirectX::XMFLOAT4 TimeParams;
            DirectX::XMFLOAT4 ViewParams;
            DirectX::XMFLOAT4 GlowParams;
        };
    } // namespace

    bool TitleCorePass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "PostProcess" / "Fullscreen_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "UI" / "TitleCore.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("TitleCorePass", "Failed to compile UI/TitleCore.ps.hlsl.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParam{};
        rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParam.Descriptor.ShaderRegister = 0;
        rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 1;
        rsDesc.pParameters = &rootParam;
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
        psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.SampleMask = UINT_MAX;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        psoDesc.RasterizerState.DepthClipEnable = FALSE;
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = hdrFormat;
        psoDesc.SampleDesc.Count = 1;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pso))))
        {
            return false;
        }

        ENGINE_LOG_INFO("TitleCorePass", "Initialized HDR 3D SDF TitleCore shader pass.");
        return true;
    }

    void TitleCorePass::Shutdown()
    {
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void TitleCorePass::Draw(
        System::RHI::GraphicsDevice& device,
        const TitleCoreParams& params,
        u32& outDrawCalls,
        f32 viewWidthOverride,
        f32 viewHeightOverride) const
    {
        if (!m_pso || !m_rootSignature)
        {
            return;
        }

        const float vw = (viewWidthOverride > 1.0f) ? viewWidthOverride : static_cast<float>(device.GetWidth());
        const float vh = (viewHeightOverride > 1.0f) ? viewHeightOverride : static_cast<float>(device.GetHeight());

        TitleCoreCBData cb{};
        cb.PrimaryColor   = { params.PrimaryColor.X, params.PrimaryColor.Y, params.PrimaryColor.Z, 1.0f };
        cb.SecondaryColor = { params.SecondaryColor.X, params.SecondaryColor.Y, params.SecondaryColor.Z, 1.0f };
        cb.CoreColor      = { params.CoreColor.X, params.CoreColor.Y, params.CoreColor.Z, 1.0f };
        cb.TimeParams     = { params.TimeSec, params.IntroProgress, params.SettingsBlend, params.WarpProgress };
        cb.ViewParams     = { vw, vh, params.MouseNormX, params.MouseNormY };
        cb.GlowParams     = { params.HoverEnergy, params.BloomPreview, params.CoreCenterXNorm, 0.0f };

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetPipelineState(m_pso.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
        cmdList->DrawInstanced(3, 1, 0, 0);
        ++outDrawCalls;
    }
} // namespace Engine::Rendering
