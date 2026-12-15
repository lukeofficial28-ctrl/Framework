#include "Engine/Rendering/Passes/TrailPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) TrailCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4 TrailParams; // x: time, y: scrollSpeed, z: dissolveStrength
        };
    } // namespace

    bool TrailPass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT rtvFormat)
    {
        Shutdown();

        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "WeaponTrail_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "WeaponTrail_PS.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("TrailPass", "Failed to compile WeaponTrail shaders.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParam{};
        rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParam.Descriptor.ShaderRegister = 0;
        rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 1;
        rsDesc.pParameters = &rootParam;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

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

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(TrailVertex, Position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, static_cast<UINT>(offsetof(TrailVertex, UV)),       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(TrailVertex, Color)),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_rootSignature.Get();
        psoDesc.VS = vsBC.ToD3D12Bytecode();
        psoDesc.PS = psBC.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(_countof(inputLayout)) };
        psoDesc.SampleMask = UINT_MAX;

        // Standard Alpha Blend with restrained HDR radiance (prevents whiteout, keeps blade arc razor-sharp)
        D3D12_BLEND_DESC blend{};
        blend.RenderTarget[0].BlendEnable = TRUE;
        blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
        blend.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
        blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
        blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.BlendState = blend;

        D3D12_RASTERIZER_DESC raster{};
        raster.FillMode = D3D12_FILL_MODE_SOLID;
        raster.CullMode = D3D12_CULL_MODE_NONE; // Visible from both sides of the slash plane
        raster.DepthClipEnable = TRUE;
        psoDesc.RasterizerState = raster;

        D3D12_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        psoDesc.DepthStencilState = depth;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = rtvFormat;
        psoDesc.DSVFormat = device.GetDepthBufferFormat();
        psoDesc.SampleDesc.Count = 1;

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_trailPSO))))
        {
            return false;
        }

        const u64 bufferBytes = static_cast<u64>(kMaxTrailVertices) * sizeof(TrailVertex);
        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resDesc.Width = bufferBytes;
        resDesc.Height = 1;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.Format = DXGI_FORMAT_UNKNOWN;
        resDesc.SampleDesc.Count = 1;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        for (u32 i = 0; i < System::RHI::kFrameCount; ++i)
        {
            if (!ENGINE_DX_CHECK(device.GetDevice()->CreateCommittedResource(
                    &heapProps,
                    D3D12_HEAP_FLAG_NONE,
                    &resDesc,
                    D3D12_RESOURCE_STATE_GENERIC_READ,
                    nullptr,
                    IID_PPV_ARGS(&m_vertexBuffers[i]))))
            {
                Shutdown();
                return false;
            }
            D3D12_RANGE readRange{ 0, 0 };
            void* mapped = nullptr;
            if (!ENGINE_DX_CHECK(m_vertexBuffers[i]->Map(0, &readRange, &mapped)))
            {
                Shutdown();
                return false;
            }
            m_mappedVertices[i] = static_cast<TrailVertex*>(mapped);
        }

        m_cpuVertices.reserve(4096);
        m_initialized = true;
        ENGINE_LOG_INFO("TrailPass", "Weapon TrailPass initialized (Catmull-Rom Spline HDR Ribbon).");
        return true;
    }

    void TrailPass::Shutdown()
    {
        for (u32 i = 0; i < System::RHI::kFrameCount; ++i)
        {
            if (m_vertexBuffers[i] && m_mappedVertices[i])
            {
                m_vertexBuffers[i]->Unmap(0, nullptr);
            }
            m_mappedVertices[i] = nullptr;
            m_vertexBuffers[i].Reset();
        }
        m_trailPSO.Reset();
        m_rootSignature.Reset();
        m_ribbons.clear();
        m_cpuVertices.clear();
        m_initialized = false;
    }

    void TrailPass::AddSample(
        const System::Math::Vector3& swordBaseWS,
        const System::Math::Vector3& swordTipWS,
        const System::Math::Vector4& color,
        f32 emissiveIntensity,
        f32 widthScale,
        f32 sampleLifetimeSec)
    {
        if (!m_initialized)
        {
            return;
        }

        TrailRibbon* activeRibbon = nullptr;
        if (!m_ribbons.empty() && m_ribbons.back().Active)
        {
            activeRibbon = &m_ribbons.back();
        }
        else
        {
            if (m_ribbons.size() >= 12)
            {
                m_ribbons.erase(m_ribbons.begin());
            }
            m_ribbons.push_back(TrailRibbon{});
            activeRibbon = &m_ribbons.back();
        }

        // Keep ribbon sleek & focused on the sharp outer blade edge so it never obscures the character
        const f32 clampedScale = std::clamp(widthScale, 0.30f, 1.50f);
        const f32 innerStartT = std::clamp(1.0f - 0.58f * clampedScale, 0.25f, 0.80f);
        const System::Math::Vector3 sharpBase{
            swordBaseWS.X + (swordTipWS.X - swordBaseWS.X) * innerStartT,
            swordBaseWS.Y + (swordTipWS.Y - swordBaseWS.Y) * innerStartT,
            swordBaseWS.Z + (swordTipWS.Z - swordBaseWS.Z) * innerStartT
        };
        const System::Math::Vector3 scaledTip{
            swordBaseWS.X + (swordTipWS.X - swordBaseWS.X) * std::min(1.05f, 0.92f + 0.12f * clampedScale),
            swordBaseWS.Y + (swordTipWS.Y - swordBaseWS.Y) * std::min(1.05f, 0.92f + 0.12f * clampedScale),
            swordBaseWS.Z + (swordTipWS.Z - swordBaseWS.Z) * std::min(1.05f, 0.92f + 0.12f * clampedScale)
        };

        // Avoid duplicate stationary samples causing spline kinks
        if (!activeRibbon->Slices.empty())
        {
            const auto& front = activeRibbon->Slices.front();
            const f32 dx = scaledTip.X - front.TipPos.X;
            const f32 dy = scaledTip.Y - front.TipPos.Y;
            const f32 dz = scaledTip.Z - front.TipPos.Z;
            if (dx * dx + dy * dy + dz * dz < 1e-5f)
            {
                return;
            }
        }

        TrailSlice slice{};
        slice.BasePos = sharpBase;
        slice.TipPos = scaledTip;
        slice.Color = color;
        slice.Emissive = std::clamp(emissiveIntensity, 0.2f, 3.5f);
        slice.Age = 0.0f;
        slice.Lifetime = std::clamp(sampleLifetimeSec, 0.05f, 0.35f);

        activeRibbon->Slices.push_front(slice);
        constexpr std::size_t kMaxSlicesPerRibbon = 48;
        if (activeRibbon->Slices.size() > kMaxSlicesPerRibbon)
        {
            activeRibbon->Slices.pop_back();
        }
    }

    void TrailPass::EndCurrentTrail()
    {
        if (!m_ribbons.empty())
        {
            m_ribbons.back().Active = false;
        }
    }

    void TrailPass::Clear()
    {
        m_ribbons.clear();
        m_cpuVertices.clear();
    }

    void TrailPass::Update(f32 deltaTimeSec)
    {
        if (m_ribbons.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }

        std::size_t writeIdx = 0;
        for (std::size_t r = 0; r < m_ribbons.size(); ++r)
        {
            auto& ribbon = m_ribbons[r];
            for (auto& s : ribbon.Slices)
            {
                s.Age += deltaTimeSec;
            }
            while (!ribbon.Slices.empty() && ribbon.Slices.back().Age >= ribbon.Slices.back().Lifetime)
            {
                ribbon.Slices.pop_back();
            }
            if (!ribbon.Slices.empty() || ribbon.Active)
            {
                if (writeIdx != r)
                {
                    m_ribbons[writeIdx] = std::move(ribbon);
                }
                ++writeIdx;
            }
        }
        m_ribbons.resize(writeIdx);
    }

    System::Math::Vector3 TrailPass::CatmullRom(
        const System::Math::Vector3& p0,
        const System::Math::Vector3& p1,
        const System::Math::Vector3& p2,
        const System::Math::Vector3& p3,
        f32 t) noexcept
    {
        const f32 t2 = t * t;
        const f32 t3 = t2 * t;
        auto eval = [&](f32 v0, f32 v1, f32 v2, f32 v3) noexcept
        {
            return 0.5f * (
                (2.0f * v1) +
                (-v0 + v2) * t +
                (2.0f * v0 - 5.0f * v1 + 4.0f * v2 - v3) * t2 +
                (-v0 + 3.0f * v1 - 3.0f * v2 + v3) * t3);
        };
        return {
            eval(p0.X, p1.X, p2.X, p3.X),
            eval(p0.Y, p1.Y, p2.Y, p3.Y),
            eval(p0.Z, p1.Z, p2.Z, p3.Z)
        };
    }

    void TrailPass::Render(
        System::RHI::GraphicsDevice& device,
        const System::Math::Matrix4x4& viewProjMatrix,
        f32 totalTimeSec,
        u32& outDrawCalls)
    {
        if (!m_initialized || m_ribbons.empty())
        {
            return;
        }

        m_cpuVertices.clear();

        struct EvalPoint
        {
            System::Math::Vector3 Base;
            System::Math::Vector3 Tip;
            System::Math::Vector4 HDRColor;
            f32 U;
        };
        std::vector<EvalPoint> curve;

        for (const auto& ribbon : m_ribbons)
        {
            const std::size_t n = ribbon.Slices.size();
            if (n < 2)
            {
                continue;
            }

            curve.clear();
            const std::size_t totalSteps = (n - 1) * kSplineSubdivisions;
            curve.reserve(totalSteps + 1);

            for (std::size_t i = 0; i + 1 < n; ++i)
            {
                const auto& s0 = ribbon.Slices[(i > 0) ? (i - 1) : 0];
                const auto& s1 = ribbon.Slices[i];
                const auto& s2 = ribbon.Slices[i + 1];
                const auto& s3 = ribbon.Slices[(i + 2 < n) ? (i + 2) : (n - 1)];

                const u32 subEnd = (i + 2 == n) ? (kSplineSubdivisions + 1) : kSplineSubdivisions;
                for (u32 step = 0; step < subEnd; ++step)
                {
                    const f32 localT = static_cast<f32>(step) / static_cast<f32>(kSplineSubdivisions);
                    const f32 globalU = static_cast<f32>(i * kSplineSubdivisions + step) / static_cast<f32>(totalSteps);

                    const f32 age = s1.Age + (s2.Age - s1.Age) * localT;
                    const f32 life = s1.Lifetime + (s2.Lifetime - s1.Lifetime) * localT;
                    const f32 ageFade = std::clamp(1.0f - (age / std::max(life, 0.01f)), 0.0f, 1.0f);
                    const f32 emissive = s1.Emissive + (s2.Emissive - s1.Emissive) * localT;

                    EvalPoint ep{};
                    ep.Base = CatmullRom(s0.BasePos, s1.BasePos, s2.BasePos, s3.BasePos, localT);
                    ep.Tip  = CatmullRom(s0.TipPos,  s1.TipPos,  s2.TipPos,  s3.TipPos,  localT);
                    ep.HDRColor = {
                        (s1.Color.X + (s2.Color.X - s1.Color.X) * localT) * emissive,
                        (s1.Color.Y + (s2.Color.Y - s1.Color.Y) * localT) * emissive,
                        (s1.Color.Z + (s2.Color.Z - s1.Color.Z) * localT) * emissive,
                        (s1.Color.W + (s2.Color.W - s1.Color.W) * localT) * ageFade
                    };
                    ep.U = globalU;
                    curve.push_back(ep);
                }
            }

            for (std::size_t i = 0; i + 1 < curve.size(); ++i)
            {
                if (m_cpuVertices.size() + 6 > kMaxTrailVertices)
                {
                    break;
                }
                const auto& a = curve[i];
                const auto& b = curve[i + 1];

                const TrailVertex vBaseA{ a.Base, { a.U, 0.0f }, a.HDRColor };
                const TrailVertex vTipA { a.Tip,  { a.U, 1.0f }, a.HDRColor };
                const TrailVertex vBaseB{ b.Base, { b.U, 0.0f }, b.HDRColor };
                const TrailVertex vTipB { b.Tip,  { b.U, 1.0f }, b.HDRColor };

                m_cpuVertices.push_back(vBaseA);
                m_cpuVertices.push_back(vTipA);
                m_cpuVertices.push_back(vTipB);

                m_cpuVertices.push_back(vBaseA);
                m_cpuVertices.push_back(vTipB);
                m_cpuVertices.push_back(vBaseB);
            }
        }

        if (m_cpuVertices.empty())
        {
            return;
        }

        const u32 vertCount = static_cast<u32>(m_cpuVertices.size());
        const u32 frameIdx = device.GetCurrentFrameIndex();
        TrailVertex* mapped = m_mappedVertices[frameIdx];
        if (!mapped)
        {
            return;
        }
        std::memcpy(mapped, m_cpuVertices.data(), static_cast<std::size_t>(vertCount) * sizeof(TrailVertex));

        TrailCBData cb{};
        cb.ViewProj = viewProjMatrix.M;
        cb.TrailParams = { totalTimeSec, 2.8f, 0.75f, 0.0f };
        const D3D12_GPU_VIRTUAL_ADDRESS cbAddr = device.GetConstantBufferRing().Upload(cb);

        D3D12_VERTEX_BUFFER_VIEW vbView{};
        vbView.BufferLocation = m_vertexBuffers[frameIdx]->GetGPUVirtualAddress();
        vbView.SizeInBytes = static_cast<UINT>(vertCount * sizeof(TrailVertex));
        vbView.StrideInBytes = static_cast<UINT>(sizeof(TrailVertex));

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetPipelineState(m_trailPSO.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, cbAddr);
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        cmdList->IASetVertexBuffers(0, 1, &vbView);
        cmdList->DrawInstanced(vertCount, 1, 0, 0);
        ++outDrawCalls;
    }
} // namespace Engine::Rendering
