#include "Engine/Rendering/Passes/SkyDomePass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) SkyDomeCBData
        {
            DirectX::XMFLOAT4X4 InvViewProj;
            DirectX::XMFLOAT4   CameraPosTime;
            DirectX::XMFLOAT4   SunDirIntensity;
            DirectX::XMFLOAT4   SkyZenith;
            DirectX::XMFLOAT4   SkyHorizon;
            DirectX::XMFLOAT4   HorizonGlow;
        };
    } // namespace

    bool SkyDomePass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq{};
        vsReq.SourcePath = shaderRoot / "Surface" / "SkyDome.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq{};
        psReq.SourcePath = shaderRoot / "Surface" / "SkyDome.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vs = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto ps = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vs.IsValid() || !ps.IsValid())
        {
            ENGINE_LOG_WARN("Rendering", "SkyDomePass shader compilation failed.");
            return false;
        }

        D3D12_ROOT_PARAMETER rp{};
        rp.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rp.Descriptor.ShaderRegister = 0;
        rp.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 1;
        rsDesc.pParameters = &rp;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

        System::RHI::ComPtr<ID3DBlob> blob, err;
        if (!ENGINE_DX_CHECK(::D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)))
        {
            return false;
        }
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&m_rootSig))))
        {
            return false;
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = m_rootSig.Get();
        pso.VS = vs.ToD3D12Bytecode();
        pso.PS = ps.ToD3D12Bytecode();

        D3D12_BLEND_DESC blend{};
        blend.RenderTarget[0].BlendEnable = FALSE;
        blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pso.BlendState = blend;
        pso.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC rast{};
        rast.FillMode = D3D12_FILL_MODE_SOLID;
        rast.CullMode = D3D12_CULL_MODE_NONE;
        rast.DepthClipEnable = FALSE;
        pso.RasterizerState = rast;

        D3D12_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        depth.StencilEnable = FALSE;
        pso.DepthStencilState = depth;

        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = hdrFormat;
        pso.DSVFormat = device.GetDepthBufferFormat();
        pso.SampleDesc.Count = 1;

        return ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&m_pso)));
    }

    void SkyDomePass::Shutdown()
    {
        m_pso.Reset();
        m_rootSig.Reset();
    }

    void SkyDomePass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        const System::Math::Vector3& lightDirection,
        const System::Math::Vector3& skyZenithColor,
        const System::Math::Vector3& skyHorizonColor,
        const System::Math::Vector3& horizonGlowColor,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSig) return;

        const f32 aspect = (device.GetHeight() > 0)
            ? (static_cast<f32>(device.GetWidth()) / static_cast<f32>(device.GetHeight()))
            : 1.7777f;
        const DirectX::XMMATRIX vp = camera.GetViewProjectionMatrix(aspect).ToXMMatrix();
        const DirectX::XMMATRIX invVP = DirectX::XMMatrixInverse(nullptr, vp);

        SkyDomeCBData cb{};
        DirectX::XMStoreFloat4x4(&cb.InvViewProj, DirectX::XMMatrixTranspose(invVP));
        cb.CameraPosTime = { camera.Position.X, camera.Position.Y, camera.Position.Z, timeSec };
        cb.SunDirIntensity = { -lightDirection.X, -lightDirection.Y, -lightDirection.Z, 0.85f };
        cb.SkyZenith = { skyZenithColor.X, skyZenithColor.Y, skyZenithColor.Z, 1.0f };
        cb.SkyHorizon = { skyHorizonColor.X, skyHorizonColor.Y, skyHorizonColor.Z, 1.0f };
        cb.HorizonGlow = { horizonGlowColor.X, horizonGlowColor.Y, horizonGlowColor.Z, 1.0f };

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSig.Get());
        cmdList->SetPipelineState(m_pso.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
        cmdList->DrawInstanced(3, 1, 0, 0);
        ++outDrawCalls;
    }
} // namespace Engine::Rendering
