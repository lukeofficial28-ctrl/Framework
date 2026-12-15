#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) ArcBoltCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4   StartPos;
            DirectX::XMFLOAT4   EndPos;
            DirectX::XMFLOAT4   CameraPos;
            DirectX::XMFLOAT4   Color;
        };
    } // namespace

    bool ArcBoltPass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "ArcBolt.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "ArcBolt.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("ArcBoltPass", "Failed to compile VFX/ArcBolt shaders.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParam{};
        rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParam.Descriptor.ShaderRegister = 0;
        rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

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
        rtBlend.DestBlend = D3D12_BLEND_ONE;
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_ONE;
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

        ENGINE_LOG_INFO("ArcBoltPass", "Initialized Electric ArcBolt VFX pass.");
        return true;
    }

    void ArcBoltPass::Shutdown()
    {
        m_bolts.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void ArcBoltPass::SpawnBolt(
        const System::Math::Vector3& startPos,
        const System::Math::Vector3& endPos,
        const System::Math::Vector3& color,
        f32 halfWidth,
        f32 lifetimeSec)
    {
        if (m_bolts.size() >= 32)
        {
            m_bolts.erase(m_bolts.begin());
        }
        m_seedCounter += 1.37f;
        m_bolts.push_back({ startPos, endPos, color, halfWidth, 0.0f, std::max(lifetimeSec, 0.05f), m_seedCounter });
    }

    void ArcBoltPass::Update(f32 deltaTimeSec) noexcept
    {
        if (deltaTimeSec <= 0.0f || m_bolts.empty())
        {
            return;
        }
        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_bolts.size(); ++i)
        {
            m_bolts[i].Age += deltaTimeSec;
            if (m_bolts[i].Age < m_bolts[i].Lifetime)
            {
                m_bolts[writeIdx++] = m_bolts[i];
            }
        }
        m_bolts.resize(writeIdx);
    }

    void ArcBoltPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature || m_bolts.empty())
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

        for (const auto& b : m_bolts)
        {
            const f32 alpha = std::clamp(1.0f - (b.Age / b.Lifetime), 0.0f, 1.0f);
            ArcBoltCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.StartPos  = { b.StartPos.X, b.StartPos.Y, b.StartPos.Z, b.HalfWidth };
            cb.EndPos    = { b.EndPos.X, b.EndPos.Y, b.EndPos.Z, b.Seed };
            cb.CameraPos = { camera.Position.X, camera.Position.Y, camera.Position.Z, timeSec };
            cb.Color     = { b.Color.X, b.Color.Y, b.Color.Z, alpha };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->DrawInstanced(6, 1, 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
