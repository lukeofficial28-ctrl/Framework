#include "Engine/Rendering/Passes/SpatialRiftPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) SpatialRiftCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4   CenterTime;     // xyz: centerWS, w: timeSec
            DirectX::XMFLOAT4   AxisU;          // xyz: slashDir * halfLen, w: ageNorm (0..1)
            DirectX::XMFLOAT4   AxisV;          // xyz: perpDir  * halfWidth, w: curveAmount
            DirectX::XMFLOAT4   PrimaryColor;   // rgb: primary HDR edge, w: glowIntensity
            DirectX::XMFLOAT4   SecondaryColor; // rgb: chromatic secondary edge, w: seed
        };
    } // namespace

    bool SpatialRiftPass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "SpatialRift.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "SpatialRift.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("SpatialRiftPass", "Failed to compile VFX/SpatialRift shaders.");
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

        // Pure Additive HDR Optical Sever: razor-sharp laser cut + chromatic glitch ticks
        // Integrates cleanly with WeaponTrail, HexBarrier, and Karis Bloom without muddy dark blobs!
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

        ENGINE_LOG_INFO("SpatialRiftPass", "Initialized 3D SpatialRift dimensional slash pass.");
        return true;
    }

    void SpatialRiftPass::Shutdown()
    {
        m_rifts.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void SpatialRiftPass::SpawnRift(
        const System::Math::Vector3& centerPos,
        const System::Math::Vector3& slashDir,
        f32 length,
        f32 width,
        f32 durationSec,
        const System::Math::Vector3& primaryColor,
        const System::Math::Vector3& secondaryColor,
        f32 glowIntensity,
        f32 curveAmount)
    {
        constexpr std::size_t kMaxActiveRifts = 28u;
        if (m_rifts.size() >= kMaxActiveRifts)
        {
            m_rifts.erase(m_rifts.begin());
        }

        System::Math::Vector3 dir = slashDir;
        const f32 len = std::sqrt(dir.X * dir.X + dir.Y * dir.Y + dir.Z * dir.Z);
        if (len > 1e-4f)
        {
            dir.X /= len;
            dir.Y /= len;
            dir.Z /= len;
        }
        else
        {
            dir = { 1.0f, 0.35f, 0.0f };
        }

        RiftInstance r{};
        r.Center = centerPos;
        r.SlashDir = dir;
        r.Length = std::max(0.8f, length);
        r.Width = std::max(0.22f, width);
        r.Age = 0.0f;
        r.Duration = std::max(0.14f, durationSec);
        r.PrimaryColor = primaryColor;
        r.SecondaryColor = secondaryColor;
        r.GlowIntensity = glowIntensity;
        r.CurveAmount = curveAmount;
        r.Seed = static_cast<f32>((++m_seedCounter * 29u) % 97u) / 97.0f;
        m_rifts.push_back(r);
    }

    void SpatialRiftPass::Update(f32 deltaTimeSec) noexcept
    {
        if (m_rifts.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }
        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_rifts.size(); ++i)
        {
            auto& r = m_rifts[i];
            r.Age += deltaTimeSec;
            if (r.Age < r.Duration)
            {
                if (writeIdx != i) m_rifts[writeIdx] = r;
                ++writeIdx;
            }
        }
        m_rifts.resize(writeIdx);
    }

    void SpatialRiftPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (m_rifts.empty() || !m_pso || !m_rootSignature)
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

        for (const auto& r : m_rifts)
        {
            // Cylindrical axis-aligned billboard along SlashDir: always faces camera cleanly without collapsing edge-on!
            System::Math::Vector3 toCam{
                camera.Position.X - r.Center.X,
                camera.Position.Y - r.Center.Y,
                camera.Position.Z - r.Center.Z
            };
            const f32 tcLen = std::sqrt(toCam.X * toCam.X + toCam.Y * toCam.Y + toCam.Z * toCam.Z);
            if (tcLen > 1e-4f)
            {
                toCam.X /= tcLen;
                toCam.Y /= tcLen;
                toCam.Z /= tcLen;
            }
            else
            {
                toCam = { 0.0f, 0.0f, -1.0f };
            }

            // cross(SlashDir, toCam)
            System::Math::Vector3 perp{
                r.SlashDir.Y * toCam.Z - r.SlashDir.Z * toCam.Y,
                r.SlashDir.Z * toCam.X - r.SlashDir.X * toCam.Z,
                r.SlashDir.X * toCam.Y - r.SlashDir.Y * toCam.X
            };
            const f32 pLen = std::sqrt(perp.X * perp.X + perp.Y * perp.Y + perp.Z * perp.Z);
            if (pLen > 1e-4f)
            {
                perp.X /= pLen;
                perp.Y /= pLen;
                perp.Z /= pLen;
            }
            else
            {
                perp = { 0.0f, 1.0f, 0.0f };
            }

            const f32 halfL = r.Length * 0.5f;
            const f32 halfW = r.Width * 0.5f;
            const f32 ageNorm = std::clamp(r.Age / r.Duration, 0.0f, 1.0f);

            SpatialRiftCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.CenterTime = { r.Center.X, r.Center.Y, r.Center.Z, timeSec };
            cb.AxisU = { r.SlashDir.X * halfL, r.SlashDir.Y * halfL, r.SlashDir.Z * halfL, ageNorm };
            cb.AxisV = { perp.X * halfW, perp.Y * halfW, perp.Z * halfW, r.CurveAmount };
            cb.PrimaryColor = { r.PrimaryColor.X, r.PrimaryColor.Y, r.PrimaryColor.Z, r.GlowIntensity };
            cb.SecondaryColor = { r.SecondaryColor.X, r.SecondaryColor.Y, r.SecondaryColor.Z, r.Seed };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->DrawInstanced(6, 1, 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
