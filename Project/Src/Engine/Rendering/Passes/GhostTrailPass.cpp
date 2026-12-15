#include "Engine/Rendering/Passes/GhostTrailPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) GhostTrailCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4X4 World;
            DirectX::XMFLOAT4X4 WorldInvTranspose;
            DirectX::XMFLOAT4   CameraPos;
            DirectX::XMFLOAT4   TintAlpha;
        };

        struct alignas(16) GhostBonePaletteCB
        {
            DirectX::XMFLOAT4X4 Bones[Animation::kMaxBones];
        };
    } // namespace

    bool GhostTrailPass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "GhostTrail.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "GhostTrail.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("GhostTrailPass", "Failed to compile VFX/GhostTrail shaders.");
            return false;
        }

        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[0].Descriptor.ShaderRegister = 0;
        params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        params[1].Descriptor.ShaderRegister = 1;
        params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 2;
        rsDesc.pParameters = params;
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
            { "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(Vertex3D, Position), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, offsetof(Vertex3D, Normal),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, offsetof(Vertex3D, TexCoord), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",        0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex3D, Color),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, offsetof(Vertex3D, Joints),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex3D, Weights),  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_rootSignature.Get();
        psoDesc.VS = vsBC.ToD3D12Bytecode();
        psoDesc.PS = psBC.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(std::size(inputLayout)) };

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
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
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

        ENGINE_LOG_INFO("GhostTrailPass", "Initialized Skinned Afterimage GhostTrail pass.");
        return true;
    }

    void GhostTrailPass::Shutdown()
    {
        m_ghosts.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void GhostTrailPass::CaptureEntity(
        const Scene::EntityRecord& entity,
        const System::Math::Vector3& tintColor,
        f32 lifetimeSec)
    {
        if (!entity.MeshRenderer.Enabled || entity.MeshRenderer.MeshAssetPath.empty())
        {
            return;
        }
        if (m_ghosts.size() >= kMaxGhosts)
        {
            m_ghosts.erase(m_ghosts.begin());
        }

        GhostSnapshot snap{};
        snap.MeshAssetPath = entity.MeshRenderer.MeshAssetPath;
        snap.WorldMatrix = entity.Transform.WorldMatrix;
        if (entity.Animator.Enabled && entity.Animator.HasEvaluatedPose())
        {
            snap.BoneMatrices = entity.Animator.GetSkinningMatrices();
        }
        snap.TintColor = tintColor;
        snap.Age = 0.0f;
        snap.Lifetime = std::max(lifetimeSec, 0.05f);
        m_ghosts.push_back(std::move(snap));
    }

    void GhostTrailPass::Update(f32 deltaTimeSec) noexcept
    {
        if (deltaTimeSec <= 0.0f || m_ghosts.empty())
        {
            return;
        }

        std::size_t writeIdx = 0;
        for (std::size_t i = 0; i < m_ghosts.size(); ++i)
        {
            m_ghosts[i].Age += deltaTimeSec;
            if (m_ghosts[i].Age < m_ghosts[i].Lifetime)
            {
                if (writeIdx != i)
                {
                    m_ghosts[writeIdx] = std::move(m_ghosts[i]);
                }
                ++writeIdx;
            }
        }
        m_ghosts.resize(writeIdx);
    }

    void GhostTrailPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        MeshLibrary& meshLibrary,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature || m_ghosts.empty())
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

        DirectX::XMFLOAT4X4 idMat{};
        DirectX::XMStoreFloat4x4(&idMat, DirectX::XMMatrixIdentity());

        for (const auto& g : m_ghosts)
        {
            const GPUMesh* mesh = meshLibrary.GetOrLoad(g.MeshAssetPath);
            if (!mesh || !mesh->IsValid())
            {
                continue;
            }

            const f32 t = std::clamp(1.0f - (g.Age / g.Lifetime), 0.0f, 1.0f);
            const f32 fadeAlpha = t * t * 0.78f;
            const DirectX::XMMATRIX worldM = g.WorldMatrix.ToXMMatrix();
            const DirectX::XMMATRIX invTrans = DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(nullptr, worldM));
            const bool hasSkin = !g.BoneMatrices.empty();

            GhostTrailCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            DirectX::XMStoreFloat4x4(&cb.World, worldM);
            DirectX::XMStoreFloat4x4(&cb.WorldInvTranspose, invTrans);
            cb.CameraPos = { camera.Position.X, camera.Position.Y, camera.Position.Z, hasSkin ? 1.0f : 0.0f };
            cb.TintAlpha = { g.TintColor.X, g.TintColor.Y, g.TintColor.Z, fadeAlpha };

            GhostBonePaletteCB bonesCB{};
            const std::size_t count = std::min<std::size_t>(g.BoneMatrices.size(), Animation::kMaxBones);
            for (std::size_t i = 0; i < count; ++i)
            {
                bonesCB.Bones[i] = g.BoneMatrices[i].M;
            }
            for (std::size_t i = count; i < Animation::kMaxBones; ++i)
            {
                bonesCB.Bones[i] = idMat;
            }

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootConstantBufferView(1, device.GetConstantBufferRing().Upload(bonesCB));
            cmdList->IASetVertexBuffers(0, 1, &mesh->GetVertexBufferView());
            cmdList->IASetIndexBuffer(&mesh->GetIndexBufferView());
            cmdList->DrawIndexedInstanced(mesh->GetIndexCount(), 1, 0, 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
