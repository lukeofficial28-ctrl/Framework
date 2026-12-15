#include "Engine/Rendering/Passes/ParticleFormationPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) FormationCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4   CameraPosTime;
            DirectX::XMFLOAT4   ColorA;
            DirectX::XMFLOAT4   ColorB;
            DirectX::XMFLOAT4   ColorC;
            DirectX::XMFLOAT4   CoreParams;
        };

        f32 HashUnit(u32 n) noexcept
        {
            const f32 x = std::sin(static_cast<f32>(n) * 127.1f + 311.7f) * 43758.5453f;
            return x - std::floor(x);
        }
    } // namespace

    bool ParticleFormationPass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "ParticleFormation.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "ParticleFormation.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("ParticleFormationPass", "Failed to compile VFX/ParticleFormation shaders.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParams[2]{};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        rootParams[1].Descriptor.ShaderRegister = 0;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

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
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;

        psoDesc.DepthStencilState.DepthEnable = TRUE;
        psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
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

        m_scratchPoints.reserve(1024);
        ENGINE_LOG_INFO("ParticleFormationPass", "Initialized GPU-Instanced 3D ParticleFormation pass (up to 1024 cubes + luminous core).");
        return true;
    }

    void ParticleFormationPass::Shutdown()
    {
        m_cores.clear();
        m_batches.clear();
        m_disintegrations.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void ParticleFormationPass::ClearFrame() noexcept
    {
        m_cores.clear();
        m_batches.clear();
    }

    void ParticleFormationPass::SubmitCubeBatch(const FormationCubeBatchSubmission& batch)
    {
        if (!batch.RelativePoints.empty())
        {
            m_batches.push_back(batch);
        }
    }

    void ParticleFormationPass::SpawnCubeDisintegration(
        const System::Math::Vector3& center,
        f32 radius,
        f32 durationSec,
        const System::Math::Vector3& colorA,
        const System::Math::Vector3& colorB,
        const System::Math::Vector3& colorC)
    {
        DisintegrationBurst burst{};
        burst.Center = center;
        burst.Radius = std::max(0.5f, radius);
        burst.Duration = std::max(0.3f, durationSec);
        burst.ColorA = colorA;
        burst.ColorB = colorB;
        burst.ColorC = colorC;

        constexpr u32 kShardCount = 280u;
        burst.Shards.reserve(kShardCount);
        for (u32 i = 0; i < kShardCount; ++i)
        {
            const f32 u = HashUnit(i * 7u + 1u) * 2.0f - 1.0f;
            const f32 th = HashUnit(i * 11u + 3u) * 2.0f * std::numbers::pi_v<f32>;
            const f32 rr = std::sqrt(std::max(0.0f, 1.0f - u * u));
            const System::Math::Vector3 dir{ rr * std::cos(th), u, rr * std::sin(th) };
            const f32 startR = HashUnit(i * 17u + 5u) * burst.Radius * 0.55f;
            const f32 speed = (3.5f + HashUnit(i * 23u + 9u) * 11.5f) * (burst.Radius * 0.45f);
            DisintegrationBurst::Shard s{};
            s.Pos = { center.X + dir.X * startR, center.Y + dir.Y * startR, center.Z + dir.Z * startR };
            s.Vel = { dir.X * speed, dir.Y * speed + 3.2f, dir.Z * speed };
            s.Scale = 0.16f + HashUnit(i * 29u + 13u) * 0.28f;
            burst.Shards.push_back(s);
        }
        m_disintegrations.push_back(std::move(burst));
    }

    void ParticleFormationPass::Update(f32 deltaTimeSec) noexcept
    {
        if (m_disintegrations.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }
        const f32 dt = std::min(deltaTimeSec, 0.05f);
        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_disintegrations.size(); ++i)
        {
            auto& b = m_disintegrations[i];
            b.Age += dt;
            if (b.Age >= b.Duration)
            {
                continue;
            }
            const f32 drag = std::exp(-2.2f * dt);
            for (auto& s : b.Shards)
            {
                s.Vel.Y -= 9.5f * dt;
                s.Vel.X *= drag;
                s.Vel.Z *= drag;
                s.Pos.X += s.Vel.X * dt;
                s.Pos.Y = std::max(0.08f, s.Pos.Y + s.Vel.Y * dt);
                s.Pos.Z += s.Vel.Z * dt;
            }
            if (writeIdx != i)
            {
                m_disintegrations[writeIdx] = std::move(b);
            }
            ++writeIdx;
        }
        m_disintegrations.resize(writeIdx);
    }

    void ParticleFormationPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature)
        {
            return;
        }
        if (m_cores.empty() && m_batches.empty() && m_disintegrations.empty())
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

        const DirectX::XMFLOAT4 dummyPt{ 0.0f, 0.0f, 0.0f, 1.0f };
        const D3D12_GPU_VIRTUAL_ADDRESS dummySrv = device.GetConstantBufferRing().Upload(dummyPt);

        // 1. Render Luminous Faceted Cores
        for (const auto& core : m_cores)
        {
            FormationCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.CameraPosTime = { camera.Position.X, camera.Position.Y, camera.Position.Z, timeSec };
            cb.ColorA = { core.BottomColor.X, core.BottomColor.Y, core.BottomColor.Z, core.Scale };
            cb.ColorB = { core.MidColor.X, core.MidColor.Y, core.MidColor.Z, core.GlowIntensity };
            cb.ColorC = { core.TopColor.X, core.TopColor.Y, core.TopColor.Z, 1.0f }; // Mode = Core
            cb.CoreParams = { core.Position.X, core.Position.Y, core.Position.Z, core.SpinSpeed };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootShaderResourceView(1, dummySrv);
            cmdList->DrawInstanced(36, 2, 0, 0);
            ++outDrawCalls;
        }

        // 2. Render Instanced 3D Crystal Cube Batches (up to 1024 per batch)
        for (const auto& batch : m_batches)
        {
            const std::size_t count = std::min<std::size_t>(batch.RelativePoints.size(), 1024u);
            if (count == 0) continue;

            m_scratchPoints.resize(count);
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto& rp = batch.RelativePoints[i];
                m_scratchPoints[i] = {
                    batch.Origin.X + rp.X,
                    batch.Origin.Y + rp.Y,
                    batch.Origin.Z + rp.Z,
                    1.0f
                };
            }
            const D3D12_GPU_VIRTUAL_ADDRESS ptsSrv = device.GetConstantBufferRing().UploadRaw(
                m_scratchPoints.data(), sizeof(DirectX::XMFLOAT4) * count);
            if (ptsSrv == 0) continue;

            FormationCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.CameraPosTime = { camera.Position.X, camera.Position.Y, camera.Position.Z, timeSec };
            cb.ColorA = { batch.ColorA.X, batch.ColorA.Y, batch.ColorA.Z, batch.CubeSize };
            cb.ColorB = { batch.ColorB.X, batch.ColorB.Y, batch.ColorB.Z, batch.GlowIntensity };
            cb.ColorC = { batch.ColorC.X, batch.ColorC.Y, batch.ColorC.Z, 0.0f }; // Mode = CubeSwarm
            cb.CoreParams = { batch.Origin.X, batch.Origin.Y, batch.Origin.Z, 1.0f };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootShaderResourceView(1, ptsSrv);
            cmdList->DrawInstanced(36, static_cast<UINT>(count), 0, 0);
            ++outDrawCalls;
        }

        // 3. Render Active Cube Disintegration Bursts
        for (const auto& burst : m_disintegrations)
        {
            const std::size_t count = std::min<std::size_t>(burst.Shards.size(), 1024u);
            if (count == 0) continue;

            const f32 lifeRatio = 1.0f - std::clamp(burst.Age / burst.Duration, 0.0f, 1.0f);
            m_scratchPoints.resize(count);
            for (std::size_t i = 0; i < count; ++i)
            {
                const auto& s = burst.Shards[i];
                m_scratchPoints[i] = { s.Pos.X, s.Pos.Y, s.Pos.Z, s.Scale * lifeRatio };
            }
            const D3D12_GPU_VIRTUAL_ADDRESS ptsSrv = device.GetConstantBufferRing().UploadRaw(
                m_scratchPoints.data(), sizeof(DirectX::XMFLOAT4) * count);
            if (ptsSrv == 0) continue;

            FormationCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            cb.CameraPosTime = { camera.Position.X, camera.Position.Y, camera.Position.Z, timeSec };
            cb.ColorA = { burst.ColorA.X, burst.ColorA.Y, burst.ColorA.Z, 1.0f };
            cb.ColorB = { burst.ColorB.X, burst.ColorB.Y, burst.ColorB.Z, 2.4f * lifeRatio };
            cb.ColorC = { burst.ColorC.X, burst.ColorC.Y, burst.ColorC.Z, 0.0f };
            cb.CoreParams = { burst.Center.X, burst.Center.Y, burst.Center.Z, 2.0f };

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootShaderResourceView(1, ptsSrv);
            cmdList->DrawInstanced(36, static_cast<UINT>(count), 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
