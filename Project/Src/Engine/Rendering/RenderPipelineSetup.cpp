#include "Engine/Rendering/RenderPipeline.h"
#include "System/Core/Logger.h"
#include "Engine/Rendering/Mesh.h"

#include <array>

namespace Engine::Rendering
{
    bool RenderPipeline::Initialize(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& shaderRoot)
    {
        if (!m_meshLibrary.Initialize(device, projectRoot))
        {
            return false;
        }

        const bool shadowOk = m_shadowMap.Initialize(device, shaderRoot);
        const bool stdOk = CreateStandard3DPipeline(device, shaderRoot);
        const bool gridOk = CreateInfiniteGridPipeline(device, shaderRoot);
        const bool debugOk = m_debugPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool particleOk = m_particlePass.Initialize(device, projectRoot, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool trailOk = m_trailPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool outlineOk = m_outlinePass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool hexOk = m_hexBarrierPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool ringOk = m_holoRingPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool ghostOk = m_ghostTrailPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool boltOk = m_arcBoltPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool formationOk = m_particleFormationPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool fissureOk = m_groundFissurePass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool riftOk = m_spatialRiftPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool auraOk = m_auraShellPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool vortexOk = m_voxelVortexPass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool skyOk = m_skyDomePass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool titleOk = m_titleCorePass.Initialize(device, shaderRoot, PostProcessSystem::kHDRFormat);
        const bool resultOk = m_resultOverlayPass.Initialize(device, shaderRoot, device.GetBackBufferFormat());
        const bool ppOk = m_postProcess.Initialize(device, shaderRoot);

        if (shadowOk && stdOk && gridOk && debugOk && particleOk && trailOk &&
            outlineOk && hexOk && ringOk && ghostOk && boltOk && formationOk && fissureOk && riftOk && auraOk && vortexOk && skyOk && titleOk && resultOk && ppOk)
        {
            ENGINE_LOG_INFO(
                "Rendering",
                "Modular DX12 RenderPipeline initialized (Standard3D GGX/IBL + SkyDomePass + OutlinePass + AuraShellPass + HexBarrierPass + HoloRingPass + GroundFissurePass + SpatialRiftPass + GhostTrailPass + ArcBoltPass + ParticleFormationPass + ParticlePass + TrailPass + VoxelVortexPass + TitleCorePass + ResultOverlayPass + Karis Bloom/FXAA).");
        }
        return stdOk && ppOk;
    }

    void RenderPipeline::Shutdown(System::RHI::GraphicsDevice& device)
    {
        device.WaitForGPU();
        m_postProcess.Shutdown(device);
        m_resultOverlayPass.Shutdown();
        m_titleCorePass.Shutdown();
        m_skyDomePass.Shutdown();
        m_voxelVortexPass.Shutdown();
        m_auraShellPass.Shutdown();
        m_spatialRiftPass.Shutdown();
        m_groundFissurePass.Shutdown();
        m_particleFormationPass.Shutdown();
        m_arcBoltPass.Shutdown();
        m_ghostTrailPass.Shutdown();
        m_holoRingPass.Shutdown();
        m_hexBarrierPass.Shutdown();
        m_outlinePass.Shutdown();
        m_trailPass.Shutdown();
        m_particlePass.Shutdown();
        m_debugPass.Shutdown();
        m_meshLibrary.Shutdown();
        m_shadowMap.Shutdown(device);

        m_gridPSO.Reset();
        m_gridRootSig.Reset();
        m_standard3DPSO.Reset();
        m_standard3DRootSig.Reset();
    }

    void RenderPipeline::OnResize(System::RHI::GraphicsDevice& device, u32 width, u32 height)
    {
        m_postProcess.OnResize(device, width, height);
    }

    bool RenderPipeline::CreateStandard3DPipeline(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot)
    {
        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = shaderRoot / "Surface" / "Standard3D_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = shaderRoot / "Surface" / "Standard3D_PS.hlsl";
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBytecode = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBytecode = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBytecode.IsValid() || !psBytecode.IsValid())
        {
            ENGINE_LOG_ERROR("Rendering", "Failed to compile Standard3D shaders.");
            return false;
        }

        D3D12_DESCRIPTOR_RANGE shadowRange{};
        shadowRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        shadowRange.NumDescriptors = 1;
        shadowRange.BaseShaderRegister = 0;

        D3D12_DESCRIPTOR_RANGE baseColorRange{};
        baseColorRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        baseColorRange.NumDescriptors = 1;
        baseColorRange.BaseShaderRegister = 1;

        D3D12_DESCRIPTOR_RANGE emissiveRange{};
        emissiveRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        emissiveRange.NumDescriptors = 1;
        emissiveRange.BaseShaderRegister = 2;

        D3D12_ROOT_PARAMETER rootParams[7]{};
        // 0: b0 PerFrameCB
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        // 1: b1 PerObjectCB
        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[1].Descriptor.ShaderRegister = 1;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        // 2: b2 BoneMatricesCB
        rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[2].Descriptor.ShaderRegister = 2;
        rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
        // 3: t0 ShadowMap SRV
        rootParams[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[3].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[3].DescriptorTable.pDescriptorRanges = &shadowRange;
        rootParams[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        // 4: t1 BaseColorTex SRV
        rootParams[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[4].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[4].DescriptorTable.pDescriptorRanges = &baseColorRange;
        rootParams[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        // 5: t2 EmissiveTex SRV
        rootParams[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[5].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[5].DescriptorTable.pDescriptorRanges = &emissiveRange;
        rootParams[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        // 6: t3 Hardware GPU Instancing StructuredBuffer<InstanceData> Root SRV
        rootParams[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
        rootParams[6].Descriptor.ShaderRegister = 3;
        rootParams[6].Descriptor.RegisterSpace = 0;
        rootParams[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_STATIC_SAMPLER_DESC staticSamplers[2]{};
        // s0: Hardware PCF Comparison Sampler
        staticSamplers[0].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        staticSamplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        staticSamplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        staticSamplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        staticSamplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        staticSamplers[0].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
        staticSamplers[0].MaxLOD = D3D12_FLOAT32_MAX;
        staticSamplers[0].ShaderRegister = 0;
        staticSamplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s1: 8x Anisotropic Wrap Sampler for crisp oblique ground & architecture textures
        staticSamplers[1].Filter = D3D12_FILTER_ANISOTROPIC;
        staticSamplers[1].MaxAnisotropy = 8;
        staticSamplers[1].AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        staticSamplers[1].MaxLOD = D3D12_FLOAT32_MAX;
        staticSamplers[1].ShaderRegister = 1;
        staticSamplers[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 7;
        rsDesc.pParameters = rootParams;
        rsDesc.NumStaticSamplers = 2;
        rsDesc.pStaticSamplers = staticSamplers;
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
                IID_PPV_ARGS(&m_standard3DRootSig))))
        {
            return false;
        }

        const D3D12_INPUT_ELEMENT_DESC inputLayout[] =
        {
            { "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(Vertex3D, Position)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, static_cast<UINT>(offsetof(Vertex3D, Normal)),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, static_cast<UINT>(offsetof(Vertex3D, TexCoord)), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR",        0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(Vertex3D, Color)),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, static_cast<UINT>(offsetof(Vertex3D, Joints)),   D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, static_cast<UINT>(offsetof(Vertex3D, Weights)),  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_standard3DRootSig.Get();
        psoDesc.VS = vsBytecode.ToD3D12Bytecode();
        psoDesc.PS = psBytecode.ToD3D12Bytecode();
        psoDesc.InputLayout = { inputLayout, static_cast<UINT>(_countof(inputLayout)) };

        D3D12_BLEND_DESC blendDesc{};
        blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.BlendState = blendDesc;
        psoDesc.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC rasterDesc{};
        rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;
        rasterDesc.CullMode = D3D12_CULL_MODE_BACK;
        rasterDesc.FrontCounterClockwise = FALSE;
        rasterDesc.DepthClipEnable = TRUE;
        psoDesc.RasterizerState = rasterDesc;

        D3D12_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = TRUE;
        depthDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        depthDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        depthDesc.StencilEnable = FALSE;
        psoDesc.DepthStencilState = depthDesc;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = PostProcessSystem::kHDRFormat;
        psoDesc.DSVFormat = device.GetDepthBufferFormat();
        psoDesc.SampleDesc.Count = 1;

        return ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_standard3DPSO)));
    }

    bool RenderPipeline::CreateInfiniteGridPipeline(
        System::RHI::GraphicsDevice& device,
        const std::filesystem::path& shaderRoot)
    {
        const std::filesystem::path gridShaderPath = shaderRoot / "Surface" / "InfiniteGrid.hlsl";

        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = gridShaderPath;
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest psReq;
        psReq.SourcePath = gridShaderPath;
        psReq.EntryPoint = L"PSMain";
        psReq.TargetProfile = L"ps_6_0";

        const auto vsBytecode = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto psBytecode = device.GetShaderCompiler().CompileFromFile(psReq);
        if (!vsBytecode.IsValid() || !psBytecode.IsValid())
        {
            ENGINE_LOG_WARN("Rendering", "Failed to compile InfiniteGrid shader.");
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
                IID_PPV_ARGS(&m_gridRootSig))))
        {
            return false;
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
        psoDesc.pRootSignature = m_gridRootSig.Get();
        psoDesc.VS = vsBytecode.ToD3D12Bytecode();
        psoDesc.PS = psBytecode.ToD3D12Bytecode();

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
        psoDesc.RasterizerState = rasterDesc;

        D3D12_DEPTH_STENCIL_DESC depthDesc{};
        depthDesc.DepthEnable = TRUE;
        depthDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        depthDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        depthDesc.StencilEnable = FALSE;
        psoDesc.DepthStencilState = depthDesc;

        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = PostProcessSystem::kHDRFormat;
        psoDesc.DSVFormat = device.GetDepthBufferFormat();
        psoDesc.SampleDesc.Count = 1;

        return ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_gridPSO)));
    }
} // namespace Engine::Rendering