#include "Engine/Rendering/Passes/OutlinePass.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <array>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) OutlineCBData
        {
            DirectX::XMFLOAT4X4 ViewProj;
            DirectX::XMFLOAT4X4 World;
            DirectX::XMFLOAT4X4 WorldInvTranspose;
            DirectX::XMFLOAT4   CameraPos;
            DirectX::XMFLOAT4   OutlineColor;
            DirectX::XMFLOAT4   Params;
        };

        struct alignas(16) OutlineBonePaletteCB
        {
            DirectX::XMFLOAT4X4 Bones[Animation::kMaxBones];
        };
    } // namespace

    bool OutlinePass::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot, DXGI_FORMAT hdrFormat)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "Surface" / "Outline.vs.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "Surface" / "Outline.ps.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBC = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBC.IsValid() || !psBC.IsValid())
        {
            ENGINE_LOG_ERROR("OutlinePass", "Failed to compile Surface/Outline shaders.");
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
        psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.SampleMask = UINT_MAX;

        // Front-face culling renders only the extruded inverted-hull silhouette shell!
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_FRONT;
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

        ENGINE_LOG_INFO("OutlinePass", "Initialized Skinned Inverted-Hull Outline pass.");
        return true;
    }

    void OutlinePass::Shutdown()
    {
        m_pso.Reset();
        m_rootSignature.Reset();
    }

    void OutlinePass::Render(
        System::RHI::GraphicsDevice& device,
        const Scene::World& world,
        const SceneCamera& camera,
        MeshLibrary& meshLibrary,
        u32& outDrawCalls) const
    {
        if (!m_pso || !m_rootSignature)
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

        OutlineBonePaletteCB identityBones{};
        DirectX::XMFLOAT4X4 idMat{};
        DirectX::XMStoreFloat4x4(&idMat, DirectX::XMMatrixIdentity());
        for (auto& b : identityBones.Bones) b = idMat;
        const D3D12_GPU_VIRTUAL_ADDRESS identityBonesAddr = device.GetConstantBufferRing().Upload(identityBones);

        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.MeshRenderer.Enabled || !entity.Combat.Enabled)
            {
                continue;
            }

            // Select outline style automatically by combat role & live state:
            //   Player alive (HEAVY) -> vivid electric cyan
            //   Player alive (SPEED) -> radiant amber-gold (clearly signals high-speed / +35% dmg taken stance)
            //   Player dead          -> luminous ghost-white (SIGNAL LOST)
            //   Enemy Poise-Broken   -> bright gold (punish window!)
            //   Enemy Recovery phase -> cool cyan (rear-gap counter window!)
            //   Enemy Enraged        -> menacing crimson rim
            DirectX::XMFLOAT4 color{ 0.0f, 0.0f, 0.0f, 0.0f };
            f32 width = 0.018f;
            f32 glow = 1.65f;

            if (entity.Combat.Team == Scene::CombatTeam::Player)
            {
                if (entity.Combat.IsDead)
                {
                    color = { 0.92f, 0.95f, 1.0f, 1.0f };
                    width = 0.022f;
                    glow = 2.15f;
                }
                else if (entity.Combat.IncomingDamageMultiplier > 1.15f)
                {
                    // SPEED stance silhouette (amber-gold)
                    color = { 1.00f, 0.72f, 0.14f, 1.0f };
                    width = 0.019f;
                    glow = 1.85f;
                }
                else
                {
                    // HEAVY stance silhouette (electric cyan)
                    color = { 0.08f, 0.72f, 1.0f, 1.0f };
                    width = 0.018f;
                    glow = 1.75f;
                }
            }
            else if (entity.Combat.Team == Scene::CombatTeam::Enemy && !entity.Combat.IsDead)
            {
                if (entity.Combat.IsPoiseBroken)
                {
                    color = { 1.00f, 0.80f, 0.18f, 1.0f };
                    width = 0.022f;
                    glow = 2.05f;
                }
                else if (entity.EnemyAI.CurrentAttackPhase == 3)
                {
                    color = { 0.18f, 0.88f, 1.00f, 1.0f };
                    width = 0.019f;
                    glow = 1.65f;
                }
                else if (entity.Combat.IsEnraged)
                {
                    color = { 1.0f, 0.14f, 0.18f, 1.0f };
                    width = 0.020f;
                    glow = 1.85f;
                }
                else if (entity.EnemyAI.ActionSetId == "Crab" && entity.Combat.HasActivePoiseArmor())
                {
                    // Metallic armored shell silhouette for Armored Crab until Poise Break!
                    color = { 0.68f, 0.80f, 0.94f, 1.0f };
                    width = 0.017f;
                    glow = 1.35f;
                }
                else
                {
                    continue;
                }
            }
            else
            {
                continue;
            }

            const GPUMesh* mesh = meshLibrary.GetOrLoad(entity.MeshRenderer.MeshAssetPath);
            if (!mesh || !mesh->IsValid())
            {
                continue;
            }

            const DirectX::XMMATRIX worldM = entity.Transform.WorldMatrix.ToXMMatrix();
            const DirectX::XMMATRIX invTrans = DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(nullptr, worldM));
            const bool hasSkin = entity.Animator.Enabled &&
                                 entity.Animator.HasEvaluatedPose() &&
                                 mesh->GetSkeleton().HasBones();

            OutlineCBData cb{};
            DirectX::XMStoreFloat4x4(&cb.ViewProj, viewProj);
            DirectX::XMStoreFloat4x4(&cb.World, worldM);
            DirectX::XMStoreFloat4x4(&cb.WorldInvTranspose, invTrans);
            cb.CameraPos = { camera.Position.X, camera.Position.Y, camera.Position.Z, hasSkin ? 1.0f : 0.0f };
            cb.OutlineColor = color;
            cb.Params = { width, 1.0f, 1.0f, glow };

            D3D12_GPU_VIRTUAL_ADDRESS bonesAddr = identityBonesAddr;
            if (hasSkin)
            {
                OutlineBonePaletteCB skinCB{};
                const auto& skinMats = entity.Animator.GetSkinningMatrices();
                const std::size_t count = std::min<std::size_t>(skinMats.size(), Animation::kMaxBones);
                for (std::size_t i = 0; i < count; ++i)
                {
                    skinCB.Bones[i] = skinMats[i].M;
                }
                for (std::size_t i = count; i < Animation::kMaxBones; ++i)
                {
                    skinCB.Bones[i] = idMat;
                }
                bonesAddr = device.GetConstantBufferRing().Upload(skinCB);
            }

            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootConstantBufferView(1, bonesAddr);
            cmdList->IASetVertexBuffers(0, 1, &mesh->GetVertexBufferView());
            cmdList->IASetIndexBuffer(&mesh->GetIndexBufferView());
            cmdList->DrawIndexedInstanced(mesh->GetIndexCount(), 1, 0, 0, 0);
            ++outDrawCalls;
        }
    }
} // namespace Engine::Rendering
