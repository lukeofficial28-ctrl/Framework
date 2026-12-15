#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) GroundFissureCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4   PosRadius;
            DirectX::XMFLOAT4   CoreColor;
            DirectX::XMFLOAT4   HotColor;
            DirectX::XMFLOAT4   Extra;
        };
    } // namespace

    bool GroundFissurePass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "GroundFissure.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "GroundFissure.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("GroundFissurePass", "Failed to compile VFX/GroundFissure shaders.");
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
        rtBlend.DestBlend = D3D12_BLEND_ONE; // Luminous additive crater glow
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

        ENGINE_LOG_INFO("GroundFissurePass", "Initialized GroundFissure crater pass.");
        return true;
    }

    void GroundFissurePass::Shutdown()
    {
        m_fissures.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void GroundFissurePass::SpawnFissure(
        const System::Math::Vector3& groundPos,
        f32 radius,
        f32 durationSec,
        const System::Math::Vector3& coreColor,
        const System::Math::Vector3& hotColor,
        f32 glowIntensity)
    {
        constexpr std::size_t kMaxActiveFissures = 24u;
        if (m_fissures.size() >= kMaxActiveFissures)
        {
            m_fissures.erase(m_fissures.begin());
        }
        FissureInstance f{};
        f.Position = groundPos;
        f.Radius = std::max(0.8f, radius);
        f.Age = 0.0f;
        f.Duration = std::max(0.3f, durationSec);
        f.CoreColor = coreColor;
        f.HotColor = hotColor;
        f.Seed = static_cast<f32>((++m_seedCounter) % 97u) / 97.0f;
        f.GlowIntensity = glowIntensity;
        m_fissures.push_back(f);
    }

    void GroundFissurePass::Update(f32 deltaTimeSec) noexcept
    {
        if (m_fissures.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }
        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_fissures.size(); ++i)
        {
            auto& f = m_fissures[i];
            f.Age += deltaTimeSec;
            if (f.Age < f.Duration)
            {
                if (writeIdx != i) m_fissures[writeIdx] = f;
                ++writeIdx;
            }
        }
        m_fissures.resize(writeIdx);
    }

    void GroundFissurePass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (m_fissures.empty() || !m_pso || !m_rootSignature)
        {
            return;
        }

        const f32 aspect = (camera.AspectOverride > 0.01f)
            ? camera.AspectOverride
            : ((device.GetHeight() > 0)
                ? (static_cast<f32>(device.GetWidth()) / static_cast<f32>(device.GetHeight()))
                : 1.777f);
        const DirectX::XMMATRIX viewProj = camera.GetViewProjectionMatrix(aspect).ToXMMatrix();

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetPipelineState(m_pso.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& f : m_fissures)
        {
            GroundFissureCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.PosRadius = { f.Position.X, f.Position.Y, f.Position.Z, f.Radius };
            cb.CoreColor = { f.CoreColor.X, f.CoreColor.Y, f.CoreColor.Z, std::clamp(f.Age / f.Duration, 0.0f, 1.0f) };
            cb.HotColor  = { f.HotColor.X, f.HotColor.Y, f.HotColor.Z, timeSec };
            cb.Extra     = { f.Seed, f.GlowIntensity, 0.0f, 0.0f };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->DrawInstanced(6, 1, 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
