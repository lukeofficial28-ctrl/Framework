#include "Engine/Rendering/Passes/AuraShellPass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) AuraShellCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4X4 World;
            DirectX::XMFLOAT4X4 WorldInvTranspose;
            DirectX::XMFLOAT4   CameraPos;      // xyz: cameraPosWS, w: hasSkinning
            DirectX::XMFLOAT4   PrimaryColor;   // rgb: primary HDR color, w: opacity
            DirectX::XMFLOAT4   SecondaryColor; // rgb: secondary highlight, w: glowIntensity
            DirectX::XMFLOAT4   ShellParams;    // x: extrudeWidth, y: baseY, z: sweepProgress (<0 = full), w: timeSec
            DirectX::XMFLOAT4   FlowParams;     // x: flowSpeed, yzw: unused
        };

        struct alignas(16) AuraBonePaletteCB
        {
            DirectX::XMFLOAT4X4 Bones[Animation::kMaxBones];
        };
    } // namespace

    bool AuraShellPass::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot,
        DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "VFX" / "AuraShell.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "VFX" / "AuraShell.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("AuraShellPass", "Failed to compile VFX/AuraShell shaders.");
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
        rtBlend.DestBlend = D3D12_BLEND_ONE; // Luminous additive plasma energy shell
        rtBlend.BlendOp = D3D12_BLEND_OP_ADD;
        rtBlend.SrcBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.DestBlendAlpha = D3D12_BLEND_ONE;
        rtBlend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        rtBlend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;
        // Skin-tight depth bias so the hex nanosuit coating sits flush on the suit with zero ballooning
        psoDesc.RasterizerState.DepthBias = -60;
        psoDesc.RasterizerState.SlopeScaledDepthBias = -1.0f;
        psoDesc.RasterizerState.DepthBiasClamp = -0.002f;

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

        ENGINE_LOG_INFO("AuraShellPass", "Initialized Skinned Full-Body AuraShell energy pass.");
        return true;
    }

    void AuraShellPass::Shutdown()
    {
        m_submissions.clear();
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void AuraShellPass::SubmitEntity(const Scene::EntityRecord& entity, const AuraShellStyle& style)
    {
        if (!entity.Active || !entity.MeshRenderer.Enabled || entity.MeshRenderer.MeshAssetPath.empty() || style.Opacity <= 0.005f)
        {
            return;
        }
        if (m_submissions.size() >= 12u)
        {
            return;
        }
        AuraSubmission sub{};
        sub.MeshAssetPath = entity.MeshRenderer.MeshAssetPath;
        sub.WorldMatrix = entity.Transform.WorldMatrix;
        sub.BasePosition = entity.Transform.Position;
        if (entity.Animator.Enabled && entity.Animator.HasEvaluatedPose())
        {
            sub.BoneMatrices = entity.Animator.GetSkinningMatrices();
        }
        sub.Style = style;
        m_submissions.push_back(std::move(sub));
    }

    void AuraShellPass::Render(
        System::RHI::GraphicsDevice& device,
        const SceneCamera& camera,
        MeshLibrary& meshLibrary,
        f32 timeSec,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature || m_submissions.empty())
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

        DirectX::XMFLOAT4X4 idMat{};
        DirectX::XMStoreFloat4x4(&idMat, DirectX::XMMatrixIdentity());

        for (const auto& s : m_submissions)
        {
            const GPUMesh* mesh = meshLibrary.GetOrLoad(s.MeshAssetPath);
            if (!mesh || !mesh->IsValid())
            {
                continue;
            }

            const DirectX::XMMATRIX worldM = s.WorldMatrix.ToXMMatrix();
            const DirectX::XMMATRIX invTrans = DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(nullptr, worldM));
            const bool hasSkin = !s.BoneMatrices.empty() && mesh->GetSkeleton().HasBones();

            AuraShellCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            DirectX::XMStoreFloat4x4(&cb.World, worldM);
            DirectX::XMStoreFloat4x4(&cb.WorldInvTranspose, invTrans);
            cb.CameraPos = { camera.Position.X, camera.Position.Y, camera.Position.Z, hasSkin ? 1.0f : 0.0f };
            cb.PrimaryColor = { s.Style.PrimaryColor.X, s.Style.PrimaryColor.Y, s.Style.PrimaryColor.Z, std::clamp(s.Style.Opacity, 0.0f, 1.0f) };
            cb.SecondaryColor = { s.Style.SecondaryColor.X, s.Style.SecondaryColor.Y, s.Style.SecondaryColor.Z, s.Style.GlowIntensity };
            cb.ShellParams = { s.Style.ExtrudeWidth, s.BasePosition.Y, s.Style.SweepProgress, timeSec };
            cb.FlowParams = { s.Style.FlowSpeed, 0.0f, 0.0f, 0.0f };

            AuraBonePaletteCB bonesCB{};
            const std::size_t count = std::min<std::size_t>(s.BoneMatrices.size(), Animation::kMaxBones);
            for (std::size_t i = 0; i < count; ++i)
            {
                bonesCB.Bones[i] = s.BoneMatrices[i].M;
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
