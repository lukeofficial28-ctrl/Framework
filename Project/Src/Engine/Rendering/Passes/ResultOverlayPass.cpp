#include "Engine/Rendering/Passes/ResultOverlayPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) ResultOverlayCBData
        {
            DirectX::XMFLOAT4 PrimaryColor;
            DirectX::XMFLOAT4 RankColor;
            DirectX::XMFLOAT4 Layout;
            DirectX::XMFLOAT4 Anim;
        };
    } // namespace

    bool ResultOverlayPass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT backBufferFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "PostProcess" / "Fullscreen_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "UI" / "ResultOverlay.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("ResultOverlayPass", "Failed to compile UI/ResultOverlay.ps.hlsl.");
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
        psoDesc.RasterizerState.DepthClipEnable = FALSE;
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = backBufferFormat;
        psoDesc.SampleDesc.Count = 1;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pso))))
        {
            return false;
        }

        ENGINE_LOG_INFO("ResultOverlayPass", "Initialized MISSION CLEAR / SIGNAL LOST cinematic overlay pass.");
        return true;
    }

    void ResultOverlayPass::Shutdown()
    {
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void ResultOverlayPass::Render(
        System::RHI::GraphicsDevice& device,
        const ResultOverlayParams& params,
        u32& outDrawCalls,
        const D3D12_VIEWPORT* outputViewport) const
    {
        if (!params.Active || !m_pso || !m_rootSignature || params.OverallAlpha <= 0.005f)
        {
            return;
        }

        const bool hasCustomVP = (outputViewport && outputViewport->Width > 1.0f && outputViewport->Height > 1.0f);
        const f32 aspect = hasCustomVP
            ? (outputViewport->Width / outputViewport->Height)
            : ((device.GetHeight() > 0)
                ? (static_cast<f32>(device.GetWidth()) / static_cast<f32>(device.GetHeight()))
                : 1.777f);

        ResultOverlayCBData cb{};
        cb.PrimaryColor = { params.PrimaryColor.X, params.PrimaryColor.Y, params.PrimaryColor.Z, params.OverallAlpha };
        cb.RankColor    = { params.RankColor.X, params.RankColor.Y, params.RankColor.Z, params.RankStampProgress };
        cb.Layout       = { aspect, params.BannerCenterY, params.LetterboxFrac, params.IsGameOver ? 1.0f : 0.0f };
        cb.Anim         = { params.TimeSec, params.BannerAlpha, params.TelemetryAlpha, params.HexCenterX };

        auto* cmdList = device.GetCommandList();
        if (hasCustomVP)
        {
            D3D12_RECT sc{};
            sc.left   = std::max<LONG>(0, static_cast<LONG>(outputViewport->TopLeftX));
            sc.top    = std::max<LONG>(0, static_cast<LONG>(outputViewport->TopLeftY));
            sc.right  = std::min<LONG>(static_cast<LONG>(device.GetWidth()),  static_cast<LONG>(outputViewport->TopLeftX + outputViewport->Width));
            sc.bottom = std::min<LONG>(static_cast<LONG>(device.GetHeight()), static_cast<LONG>(outputViewport->TopLeftY + outputViewport->Height));
            cmdList->RSSetViewports(1, outputViewport);
            cmdList->RSSetScissorRects(1, &sc);
        }

        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetPipelineState(m_pso.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
        cmdList->DrawInstanced(3, 1, 0, 0);
        ++outDrawCalls;

        if (hasCustomVP)
        {
            D3D12_VIEWPORT fullVP{ 0.0f, 0.0f, static_cast<float>(device.GetWidth()), static_cast<float>(device.GetHeight()), 0.0f, 1.0f };
            D3D12_RECT fullSc{ 0, 0, static_cast<LONG>(device.GetWidth()), static_cast<LONG>(device.GetHeight()) };
            cmdList->RSSetViewports(1, &fullVP);
            cmdList->RSSetScissorRects(1, &fullSc);
        }
    }
} // namespace Engine::Rendering
