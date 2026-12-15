#include "Engine/Rendering/Passes/DebugPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) DebugLineCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
        };

        System::Math::Vector3 TransformPoint(const System::Math::Vector3& p, const System::Math::Matrix4x4& m) noexcept
        {
            const DirectX::XMVECTOR v = DirectX::XMVectorSet(p.X, p.Y, p.Z, 1.0f);
            return System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(v, m.ToXMMatrix()));
        }

        System::Math::Vector3 TransformVector(const System::Math::Vector3& v, const System::Math::Matrix4x4& m) noexcept
        {
            const DirectX::XMVECTOR xv = DirectX::XMVectorSet(v.X, v.Y, v.Z, 0.0f);
            return System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformNormal(xv, m.ToXMMatrix()));
        }

        System::Math::Vector3 AddVec3(const System::Math::Vector3& a, const System::Math::Vector3& b) noexcept
        {
            return { a.X + b.X, a.Y + b.Y, a.Z + b.Z };
        }

        System::Math::Vector3 ScaleVec3(const System::Math::Vector3& v, f32 s) noexcept
        {
            return { v.X * s, v.Y * s, v.Z * s };
        }
    } // namespace

    bool DebugPass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT rtvFormat)
    {
        Shutdown();

        const std::filesystem::path shaderPath = shaderRoot / "System" / "DebugLine.hlsl";

        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderPath;
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderPath;
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBytecode = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBytecode = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBytecode.IsValid() || !psBytecode.IsValid())
        {
            ENGINE_LOG_ERROR("DebugPass", "Failed to compile DebugLine.hlsl.");
            return false;
        }

        D3D12_ROOT_PARAMETER rootParam{};
        rootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParam.Descriptor.ShaderRegister = 0;
        rootParam.Descriptor.RegisterSpace = 0;
        rootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 1;
        rsDesc.pParameters = &rootParam;
        rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        System::RHI::ComPtr<ID3DBlob> serializedRootSig;
        System::RHI::ComPtr<ID3DBlob> errorBlob;
        if (!ENGINE_DX_CHECK(::D3D12SerializeRootSignature(
                &rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRootSig, &errorBlob)))
        {
            return false;
        }

        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateRootSignature(
                0,
                serializedRootSig->GetBufferPointer(),
                serializedRootSig->GetBufferSize(),
                IID_PPV_ARGS(&m_rootSignature))))
        {
            return false;
        }

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(DebugLineVertex, Position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(DebugLineVertex, Color)),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_rootSignature.Get();
        psoDesc.VS = vsBytecode.ToD3D12Bytecode();
        psoDesc.PS = psBytecode.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(_countof(inputLayout)) };

        D3D12_BLEND_DESC blendDesc{};
        blendDesc.RenderTarget[0].BlendEnable = TRUE;
        blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
        blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
        blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.BlendState = blendDesc;
        psoDesc.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC rasterDesc{};
        rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;
        rasterDesc.CullMode = D3D12_CULL_MODE_NONE;
        rasterDesc.DepthClipEnable = TRUE;
        rasterDesc.AntialiasedLineEnable = TRUE;
        psoDesc.RasterizerState = rasterDesc;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = rtvFormat;
        psoDesc.DSVFormat = device.GetDepthBufferFormat();
        psoDesc.SampleDesc.Count = 1;

        // 1. Depth-tested wireframe PSO
        psoDesc.DepthStencilState.DepthEnable = TRUE;
        psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_depthTestedPSO))))
        {
            return false;
        }

        // 2. X-Ray overlay wireframe PSO (always visible over geometry for bones & HitBoxes)
        psoDesc.DepthStencilState.DepthEnable = FALSE;
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_overlayPSO))))
        {
            return false;
        }

        // 3. Translucent volume fill PSO (TriangleList, X-Ray overlay, soft alpha for readable 3D HitBoxes)
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.RasterizerState.AntialiasedLineEnable = FALSE;
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_fillOverlayPSO))))
        {
            return false;
        }

        // Create persistently mapped per-frame dynamic line+fill vertex buffers
        const u64 bufferBytes = static_cast<u64>(kMaxTotalVertices) * sizeof(DebugLineVertex);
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
            m_mappedVertices[i] = static_cast<DebugLineVertex*>(mapped);
        }

        m_depthVertices.reserve(4096);
        m_overlayVertices.reserve(8192);
        m_fillVertices.reserve(8192);
        m_initialized = true;
        ENGINE_LOG_INFO("DebugPass", "DebugPass initialized (LineList Depth/Overlay + Translucent Volume Fill PSOs).");
        return true;
    }

    void DebugPass::Shutdown()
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
        m_fillOverlayPSO.Reset();
        m_overlayPSO.Reset();
        m_depthTestedPSO.Reset();
        m_rootSignature.Reset();
        m_depthVertices.clear();
        m_overlayVertices.clear();
        m_fillVertices.clear();
        m_initialized = false;
    }

    void DebugPass::BeginFrame()
    {
        m_depthVertices.clear();
        m_overlayVertices.clear();
        m_fillVertices.clear();
    }

    void DebugPass::PushVertexPair(
        const System::Math::Vector3& a,
        const System::Math::Vector3& b,
        const System::Math::Vector4& color,
        bool depthTested)
    {
        auto& target = depthTested ? m_depthVertices : m_overlayVertices;
        if (m_depthVertices.size() + m_overlayVertices.size() + 2 > kMaxLineVertices)
        {
            return;
        }
        target.push_back({ a, color });
        target.push_back({ b, color });
    }

    void DebugPass::DrawTriangleFilled(
        const System::Math::Vector3& a,
        const System::Math::Vector3& b,
        const System::Math::Vector3& c,
        const System::Math::Vector4& color)
    {
        if (m_fillVertices.size() + 3 > kMaxFillVertices)
        {
            return;
        }
        m_fillVertices.push_back({ a, color });
        m_fillVertices.push_back({ b, color });
        m_fillVertices.push_back({ c, color });
    }

    void DebugPass::PushTriangle(
        const System::Math::Vector3& a,
        const System::Math::Vector3& b,
        const System::Math::Vector3& c,
        const System::Math::Vector4& color)
    {
        if (!m_fillEnabled || m_fillVertices.size() + 3 > kMaxFillVertices)
        {
            return;
        }
        m_fillVertices.push_back({ a, color });
        m_fillVertices.push_back({ b, color });
        m_fillVertices.push_back({ c, color });
    }

    void DebugPass::PushQuad(
        const System::Math::Vector3& a,
        const System::Math::Vector3& b,
        const System::Math::Vector3& c,
        const System::Math::Vector3& d,
        const System::Math::Vector4& color)
    {
        PushTriangle(a, b, c, color);
        PushTriangle(a, c, d, color);
    }

    void DebugPass::DrawLine(
        const System::Math::Vector3& start,
        const System::Math::Vector3& end,
        const System::Math::Vector4& color,
        bool depthTested)
    {
        PushVertexPair(start, end, color, depthTested);
    }

    void DebugPass::DrawSphere(
        const System::Math::Vector3& center,
        f32 radius,
        const System::Math::Vector4& color,
        u32 segments,
        bool depthTested)
    {
        const u32 segs = std::max<u32>(segments, 8);
        const f32 step = (2.0f * std::numbers::pi_v<f32>) / static_cast<f32>(segs);

        for (u32 i = 0; i < segs; ++i)
        {
            const f32 a0 = static_cast<f32>(i) * step;
            const f32 a1 = static_cast<f32>(i + 1) * step;
            const f32 c0 = std::cos(a0) * radius;
            const f32 s0 = std::sin(a0) * radius;
            const f32 c1 = std::cos(a1) * radius;
            const f32 s1 = std::sin(a1) * radius;

            // XY ring
            PushVertexPair({ center.X + c0, center.Y + s0, center.Z }, { center.X + c1, center.Y + s1, center.Z }, color, depthTested);
            // XZ ring
            PushVertexPair({ center.X + c0, center.Y, center.Z + s0 }, { center.X + c1, center.Y, center.Z + s1 }, color, depthTested);
            // YZ ring
            PushVertexPair({ center.X, center.Y + c0, center.Z + s0 }, { center.X, center.Y + c1, center.Z + s1 }, color, depthTested);
        }

        // Translucent 3D spherical shell fill for clear depth & volume perception
        if (m_fillEnabled && !depthTested)
        {
            constexpr u32 kStacks = 6;
            constexpr u32 kSlices = 12;
            const f32 pi = std::numbers::pi_v<f32>;
            const System::Math::Vector4 fillCol{ color.X, color.Y, color.Z, std::clamp(color.W * 0.14f, 0.05f, 0.20f) };

            for (u32 st = 0; st < kStacks; ++st)
            {
                const f32 phi0 = -0.5f * pi + (static_cast<f32>(st) / static_cast<f32>(kStacks)) * pi;
                const f32 phi1 = -0.5f * pi + (static_cast<f32>(st + 1) / static_cast<f32>(kStacks)) * pi;
                const f32 y0 = std::sin(phi0) * radius;
                const f32 r0 = std::cos(phi0) * radius;
                const f32 y1 = std::sin(phi1) * radius;
                const f32 r1 = std::cos(phi1) * radius;

                for (u32 sl = 0; sl < kSlices; ++sl)
                {
                    const f32 th0 = (static_cast<f32>(sl) / static_cast<f32>(kSlices)) * (2.0f * pi);
                    const f32 th1 = (static_cast<f32>(sl + 1) / static_cast<f32>(kSlices)) * (2.0f * pi);
                    const System::Math::Vector3 p00{ center.X + std::cos(th0) * r0, center.Y + y0, center.Z + std::sin(th0) * r0 };
                    const System::Math::Vector3 p10{ center.X + std::cos(th1) * r0, center.Y + y0, center.Z + std::sin(th1) * r0 };
                    const System::Math::Vector3 p01{ center.X + std::cos(th0) * r1, center.Y + y1, center.Z + std::sin(th0) * r1 };
                    const System::Math::Vector3 p11{ center.X + std::cos(th1) * r1, center.Y + y1, center.Z + std::sin(th1) * r1 };
                    PushQuad(p00, p10, p11, p01, fillCol);
                }
            }
        }
    }

    void DebugPass::DrawCapsule(
        const System::Math::Vector3& center,
        const System::Math::Matrix4x4& orientationMatrix,
        f32 radius,
        f32 halfHeight,
        const System::Math::Vector4& color,
        u32 segments,
        bool depthTested)
    {
        if (halfHeight <= 1e-4f)
        {
            DrawSphere(center, radius, color, segments, depthTested);
            return;
        }

        // Extract orthonormal axes from orientationMatrix (capsule extends along local Z axis to align with sword blade)
        System::Math::Vector3 axisX = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 1.0f, 0.0f, 0.0f }, orientationMatrix).ToXMVector()));
        System::Math::Vector3 axisY = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 0.0f, 1.0f, 0.0f }, orientationMatrix).ToXMVector()));
        System::Math::Vector3 axisZ = System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 0.0f, 0.0f, 1.0f }, orientationMatrix).ToXMVector()));

        const System::Math::Vector3 capPos = AddVec3(center, ScaleVec3(axisZ, halfHeight));
        const System::Math::Vector3 capNeg = AddVec3(center, ScaleVec3(axisZ, -halfHeight));

        const u32 segs = std::max<u32>(segments, 8);
        const f32 step = (2.0f * std::numbers::pi_v<f32>) / static_cast<f32>(segs);

        // Two cap rings
        for (u32 i = 0; i < segs; ++i)
        {
            const f32 a0 = static_cast<f32>(i) * step;
            const f32 a1 = static_cast<f32>(i + 1) * step;
            const System::Math::Vector3 off0 = AddVec3(ScaleVec3(axisX, std::cos(a0) * radius), ScaleVec3(axisY, std::sin(a0) * radius));
            const System::Math::Vector3 off1 = AddVec3(ScaleVec3(axisX, std::cos(a1) * radius), ScaleVec3(axisY, std::sin(a1) * radius));

            PushVertexPair(AddVec3(capPos, off0), AddVec3(capPos, off1), color, depthTested);
            PushVertexPair(AddVec3(capNeg, off0), AddVec3(capNeg, off1), color, depthTested);
        }

        // Four longitudinal cylinder rails
        const System::Math::Vector3 railOffsets[4] =
        {
            ScaleVec3(axisX,  radius),
            ScaleVec3(axisX, -radius),
            ScaleVec3(axisY,  radius),
            ScaleVec3(axisY, -radius)
        };
        for (const auto& off : railOffsets)
        {
            PushVertexPair(AddVec3(capNeg, off), AddVec3(capPos, off), color, depthTested);
        }

        // Hemisphere arcs at both ends (XZ and YZ planes)
        const u32 halfSegs = std::max<u32>(segs / 2, 4);
        const f32 arcStep = std::numbers::pi_v<f32> / static_cast<f32>(halfSegs);
        for (u32 i = 0; i < halfSegs; ++i)
        {
            const f32 a0 = static_cast<f32>(i) * arcStep;
            const f32 a1 = static_cast<f32>(i + 1) * arcStep;
            const f32 c0 = std::cos(a0) * radius;
            const f32 s0 = std::sin(a0) * radius;
            const f32 c1 = std::cos(a1) * radius;
            const f32 s1 = std::sin(a1) * radius;

            // +Z hemisphere
            PushVertexPair(
                AddVec3(capPos, AddVec3(ScaleVec3(axisX, c0), ScaleVec3(axisZ, s0))),
                AddVec3(capPos, AddVec3(ScaleVec3(axisX, c1), ScaleVec3(axisZ, s1))),
                color, depthTested);
            PushVertexPair(
                AddVec3(capPos, AddVec3(ScaleVec3(axisY, c0), ScaleVec3(axisZ, s0))),
                AddVec3(capPos, AddVec3(ScaleVec3(axisY, c1), ScaleVec3(axisZ, s1))),
                color, depthTested);

            // -Z hemisphere
            PushVertexPair(
                AddVec3(capNeg, AddVec3(ScaleVec3(axisX, c0), ScaleVec3(axisZ, -s0))),
                AddVec3(capNeg, AddVec3(ScaleVec3(axisX, c1), ScaleVec3(axisZ, -s1))),
                color, depthTested);
            PushVertexPair(
                AddVec3(capNeg, AddVec3(ScaleVec3(axisY, c0), ScaleVec3(axisZ, -s0))),
                AddVec3(capNeg, AddVec3(ScaleVec3(axisY, c1), ScaleVec3(axisZ, -s1))),
                color, depthTested);
        }
    }

    void DebugPass::DrawOBB(
        const System::Math::Vector3& center,
        const System::Math::Vector3& halfExtents,
        const System::Math::Matrix4x4& orientationMatrix,
        const System::Math::Vector4& color,
        bool depthTested)
    {
        const System::Math::Vector3 ax = ScaleVec3(System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 1.0f, 0.0f, 0.0f }, orientationMatrix).ToXMVector())), halfExtents.X);
        const System::Math::Vector3 ay = ScaleVec3(System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 0.0f, 1.0f, 0.0f }, orientationMatrix).ToXMVector())), halfExtents.Y);
        const System::Math::Vector3 az = ScaleVec3(System::Math::Vector3::FromXMVector(
            DirectX::XMVector3Normalize(TransformVector({ 0.0f, 0.0f, 1.0f }, orientationMatrix).ToXMVector())), halfExtents.Z);

        System::Math::Vector3 c[8];
        int idx = 0;
        for (int sx = -1; sx <= 1; sx += 2)
        {
            for (int sy = -1; sy <= 1; sy += 2)
            {
                for (int sz = -1; sz <= 1; sz += 2)
                {
                    c[idx++] = AddVec3(
                        center,
                        AddVec3(ScaleVec3(ax, static_cast<f32>(sx)),
                            AddVec3(ScaleVec3(ay, static_cast<f32>(sy)), ScaleVec3(az, static_cast<f32>(sz)))));
                }
            }
        }

        const int edges[12][2] =
        {
            {0, 1}, {2, 3}, {4, 5}, {6, 7},
            {0, 2}, {1, 3}, {4, 6}, {5, 7},
            {0, 4}, {1, 5}, {2, 6}, {3, 7}
        };
        for (const auto& e : edges)
        {
            PushVertexPair(c[e[0]], c[e[1]], color, depthTested);
        }

        // Translucent 6-face volume fill + center crosshair for unmistakable 3D spatial readability
        if (m_fillEnabled && !depthTested)
        {
            const System::Math::Vector4 fillCol{ color.X, color.Y, color.Z, std::clamp(color.W * 0.16f, 0.06f, 0.22f) };
            PushQuad(c[0], c[1], c[3], c[2], fillCol); // -X
            PushQuad(c[4], c[6], c[7], c[5], fillCol); // +X
            PushQuad(c[0], c[4], c[5], c[1], fillCol); // -Y
            PushQuad(c[2], c[3], c[7], c[6], fillCol); // +Y
            PushQuad(c[0], c[2], c[6], c[4], fillCol); // -Z
            PushQuad(c[1], c[5], c[7], c[3], fillCol); // +Z
        }
        const f32 crossSz = 0.09f;
        PushVertexPair({ center.X - crossSz, center.Y, center.Z }, { center.X + crossSz, center.Y, center.Z }, color, depthTested);
        PushVertexPair({ center.X, center.Y - crossSz, center.Z }, { center.X, center.Y + crossSz, center.Z }, color, depthTested);
        PushVertexPair({ center.X, center.Y, center.Z - crossSz }, { center.X, center.Y, center.Z + crossSz }, color, depthTested);
    }

    void DebugPass::DrawFan(
        const System::Math::Vector3& origin,
        const System::Math::Matrix4x4& orientationMatrix,
        f32 radius,
        f32 angleDegrees,
        f32 height,
        const System::Math::Vector4& color,
        u32 segments,
        bool depthTested)
    {
        const u32 segs = std::max<u32>(segments, 8);
        const f32 halfH = std::max(0.15f, height * 0.5f);
        const f32 halfAngleRad = DirectX::XMConvertToRadians(std::clamp(angleDegrees, 10.0f, 360.0f) * 0.5f);

        System::Math::Vector3 fwd = TransformVector({ 0.0f, 0.0f, 1.0f }, orientationMatrix);
        fwd.Y = 0.0f;
        const f32 fLen = std::sqrt(fwd.X * fwd.X + fwd.Z * fwd.Z);
        if (fLen > 1e-4f)
        {
            fwd.X /= fLen;
            fwd.Z /= fLen;
        }
        else
        {
            fwd = { 0.0f, 0.0f, 1.0f };
        }
        const System::Math::Vector3 right{ fwd.Z, 0.0f, -fwd.X };

        const System::Math::Vector3 botOrigin{ origin.X, origin.Y - halfH, origin.Z };
        const System::Math::Vector3 topOrigin{ origin.X, origin.Y + halfH, origin.Z };
        PushVertexPair(botOrigin, topOrigin, color, depthTested);

        const System::Math::Vector4 fillCol{ color.X, color.Y, color.Z, std::clamp(color.W * 0.16f, 0.06f, 0.22f) };
        const System::Math::Vector4 floorFillCol{ color.X, color.Y, color.Z, std::clamp(color.W * 0.22f, 0.08f, 0.28f) };

        System::Math::Vector3 prevBot{};
        System::Math::Vector3 prevTop{};
        for (u32 i = 0; i <= segs; ++i)
        {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(segs);
            const f32 a = -halfAngleRad + t * (2.0f * halfAngleRad);
            const f32 sa = std::sin(a) * radius;
            const f32 ca = std::cos(a) * radius;
            const System::Math::Vector3 dirOff{
                fwd.X * ca + right.X * sa,
                0.0f,
                fwd.Z * ca + right.Z * sa
            };
            const System::Math::Vector3 curBot = AddVec3(botOrigin, dirOff);
            const System::Math::Vector3 curTop = AddVec3(topOrigin, dirOff);

            if (i == 0 || i == segs)
            {
                PushVertexPair(botOrigin, curBot, color, depthTested);
                PushVertexPair(topOrigin, curTop, color, depthTested);
                PushVertexPair(curBot, curTop, color, depthTested);
                if (m_fillEnabled && !depthTested)
                {
                    PushQuad(botOrigin, curBot, curTop, topOrigin, fillCol);
                }
            }
            if (i > 0)
            {
                PushVertexPair(prevBot, curBot, color, depthTested);
                PushVertexPair(prevTop, curTop, color, depthTested);
                if (m_fillEnabled && !depthTested)
                {
                    PushTriangle(botOrigin, prevBot, curBot, floorFillCol);
                    PushTriangle(topOrigin, prevTop, curTop, fillCol);
                    PushQuad(prevBot, curBot, curTop, prevTop, fillCol);
                }
                if (i == segs / 2)
                {
                    PushVertexPair(curBot, curTop, color, depthTested);
                    // Forward center rib so swing direction is immediately visible
                    PushVertexPair(botOrigin, curBot, color, depthTested);
                }
            }
            prevBot = curBot;
            prevTop = curTop;
        }
    }

    void DebugPass::DrawSkeleton(
        const Animation::Skeleton& skeleton,
        const std::vector<System::Math::Matrix4x4>& boneModelMatrices,
        const System::Math::Matrix4x4& entityWorldMatrix,
        const System::Math::Vector4& boneColor,
        const System::Math::Vector4& jointColor)
    {
        const std::size_t count = std::min(skeleton.Bones.size(), boneModelMatrices.size());
        if (count == 0)
        {
            return;
        }

        std::vector<System::Math::Vector3> jointPositions(count);
        for (std::size_t i = 0; i < count; ++i)
        {
            const System::Math::Matrix4x4 boneWorld = System::Math::Matrix4x4::FromXMMatrix(
                boneModelMatrices[i].ToXMMatrix() * entityWorldMatrix.ToXMMatrix());
            jointPositions[i] = TransformPoint({ 0.0f, 0.0f, 0.0f }, boneWorld);

            // Joint cross marker
            const f32 markerSize = 0.045f;
            const auto& p = jointPositions[i];
            PushVertexPair({ p.X - markerSize, p.Y, p.Z }, { p.X + markerSize, p.Y, p.Z }, jointColor, false);
            PushVertexPair({ p.X, p.Y - markerSize, p.Z }, { p.X, p.Y + markerSize, p.Z }, jointColor, false);
            PushVertexPair({ p.X, p.Y, p.Z - markerSize }, { p.X, p.Y, p.Z + markerSize }, jointColor, false);
        }

        for (std::size_t i = 0; i < count; ++i)
        {
            const i32 parentIdx = skeleton.Bones[i].ParentIndex;
            if (parentIdx >= 0 && static_cast<std::size_t>(parentIdx) < count)
            {
                PushVertexPair(jointPositions[static_cast<std::size_t>(parentIdx)], jointPositions[i], boneColor, false);
            }
        }
    }

    void DebugPass::Render(
        System::RHI::GraphicsDevice& device,
        const System::Math::Matrix4x4& viewProjMatrix,
        u32& outDrawCalls)
    {
        if (!m_initialized || (m_depthVertices.empty() && m_overlayVertices.empty() && m_fillVertices.empty()))
        {
            return;
        }

        const u32 frameIdx = device.GetCurrentFrameIndex();
        DebugLineVertex* dst = m_mappedVertices[frameIdx];
        if (!dst)
        {
            return;
        }

        const u32 depthCount = static_cast<u32>(m_depthVertices.size());
        const u32 overlayCount = static_cast<u32>(m_overlayVertices.size());
        const u32 fillCount = static_cast<u32>(m_fillVertices.size());
        const u32 totalCount = depthCount + overlayCount + fillCount;
        if (totalCount == 0 || totalCount > kMaxTotalVertices)
        {
            return;
        }

        if (depthCount > 0)
        {
            std::memcpy(dst, m_depthVertices.data(), static_cast<std::size_t>(depthCount) * sizeof(DebugLineVertex));
        }
        if (overlayCount > 0)
        {
            std::memcpy(dst + depthCount, m_overlayVertices.data(), static_cast<std::size_t>(overlayCount) * sizeof(DebugLineVertex));
        }
        if (fillCount > 0)
        {
            std::memcpy(dst + depthCount + overlayCount, m_fillVertices.data(), static_cast<std::size_t>(fillCount) * sizeof(DebugLineVertex));
        }

        DebugLineCBData cb{};
        cb.ViewProj = viewProjMatrix.M;
        const D3D12_GPU_VIRTUAL_ADDRESS cbAddr = device.GetConstantBufferRing().Upload(cb);

        D3D12_VERTEX_BUFFER_VIEW vbView{};
        vbView.BufferLocation = m_vertexBuffers[frameIdx]->GetGPUVirtualAddress();
        vbView.SizeInBytes = static_cast<UINT>(totalCount * sizeof(DebugLineVertex));
        vbView.StrideInBytes = static_cast<UINT>(sizeof(DebugLineVertex));

        auto* cmdList = device.GetCommandList();
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, cbAddr);
        cmdList->IASetVertexBuffers(0, 1, &vbView);

        // Draw translucent volume fills FIRST so crisp wireframe edges render cleanly on top
        if (fillCount > 0 && m_fillOverlayPSO)
        {
            cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            cmdList->SetPipelineState(m_fillOverlayPSO.Get());
            cmdList->DrawInstanced(fillCount, 1, depthCount + overlayCount, 0);
            ++outDrawCalls;
        }

        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
        if (depthCount > 0)
        {
            cmdList->SetPipelineState(m_depthTestedPSO.Get());
            cmdList->DrawInstanced(depthCount, 1, 0, 0);
            ++outDrawCalls;
        }
        if (overlayCount > 0)
        {
            cmdList->SetPipelineState(m_overlayPSO.Get());
            cmdList->DrawInstanced(overlayCount, 1, depthCount, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
