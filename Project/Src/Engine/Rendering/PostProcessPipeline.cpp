#include "Engine/Rendering/PostProcessPipeline.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Rendering
{
    namespace
    {
        struct alignas(16) PostProcessCBData
        {
            DirectX::XMFLOAT4 BloomParams;   // x: threshold, y: softKnee, z: bloomIntensity, w: exposure
            DirectX::XMFLOAT4 BlurParams;    // xy: stepUV or invResolution
            DirectX::XMFLOAT4 GradeParams;   // x: desaturation, y: chromaticAberration, z: vignetteAdd, w: preserveEnergy
            DirectX::XMFLOAT4 VignetteColor; // rgb: vignette tint, w: flashAmount
        };

        void TransitionResource(
            ID3D12GraphicsCommandList* cmdList,
            ID3D12Resource* resource,
            D3D12_RESOURCE_STATES& currentState,
            D3D12_RESOURCE_STATES targetState)
        {
            if (!resource || currentState == targetState)
            {
                return;
            }
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = resource;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = currentState;
            barrier.Transition.StateAfter = targetState;
            cmdList->ResourceBarrier(1, &barrier);
            currentState = targetState;
        }
    } // namespace

    bool PostProcessSystem::Initialize(System::RHI::GraphicsDevice& device, const std::filesystem::path& shaderRoot)
    {
        const std::filesystem::path ppDir = shaderRoot / "PostProcess";

        System::RHI::ShaderCompileRequest vsReq;
        vsReq.SourcePath = ppDir / "Fullscreen_VS.hlsl";
        vsReq.EntryPoint = L"VSMain";
        vsReq.TargetProfile = L"vs_6_0";

        System::RHI::ShaderCompileRequest extractReq;
        extractReq.SourcePath = ppDir / "BloomExtract_PS.hlsl";
        extractReq.EntryPoint = L"PSMain";
        extractReq.TargetProfile = L"ps_6_0";

        System::RHI::ShaderCompileRequest blurReq;
        blurReq.SourcePath = ppDir / "GaussianBlur_PS.hlsl";
        blurReq.EntryPoint = L"PSMain";
        blurReq.TargetProfile = L"ps_6_0";

        System::RHI::ShaderCompileRequest compReq;
        compReq.SourcePath = ppDir / "PostProcess_PS.hlsl";
        compReq.EntryPoint = L"PSMain";
        compReq.TargetProfile = L"ps_6_0";

        System::RHI::ShaderCompileRequest fxaaReq;
        fxaaReq.SourcePath = ppDir / "FXAA.ps.hlsl";
        fxaaReq.EntryPoint = L"PSMain";
        fxaaReq.TargetProfile = L"ps_6_0";

        const auto vsBC = device.GetShaderCompiler().CompileFromFile(vsReq);
        const auto extractBC = device.GetShaderCompiler().CompileFromFile(extractReq);
        const auto blurBC = device.GetShaderCompiler().CompileFromFile(blurReq);
        const auto compBC = device.GetShaderCompiler().CompileFromFile(compReq);
        const auto fxaaBC = device.GetShaderCompiler().CompileFromFile(fxaaReq);

        if (!vsBC.IsValid() || !extractBC.IsValid() || !blurBC.IsValid() || !compBC.IsValid() || !fxaaBC.IsValid())
        {
            ENGINE_LOG_ERROR("PostProcess", "Failed to compile HDR/Bloom/FXAA PostProcess shaders.");
            return false;
        }

        // Root Signature: b0 (CBV), t0 (SRV table), t1 (SRV table), s0 (LinearClamp static sampler)
        D3D12_DESCRIPTOR_RANGE srvRange0{};
        srvRange0.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvRange0.NumDescriptors = 1;
        srvRange0.BaseShaderRegister = 0;

        D3D12_DESCRIPTOR_RANGE srvRange1{};
        srvRange1.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvRange1.NumDescriptors = 1;
        srvRange1.BaseShaderRegister = 1;

        D3D12_ROOT_PARAMETER rootParams[3]{};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[1].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[1].DescriptorTable.pDescriptorRanges = &srvRange0;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[2].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[2].DescriptorTable.pDescriptorRanges = &srvRange1;
        rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.ShaderRegister = 0;
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rsDesc{};
        rsDesc.NumParameters = 3;
        rsDesc.pParameters = rootParams;
        rsDesc.NumStaticSamplers = 1;
        rsDesc.pStaticSamplers = &sampler;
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

        D3D12_BLEND_DESC blend{};
        blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        psoDesc.BlendState = blend;
        psoDesc.SampleMask = UINT_MAX;

        D3D12_RASTERIZER_DESC raster{};
        raster.FillMode = D3D12_FILL_MODE_SOLID;
        raster.CullMode = D3D12_CULL_MODE_NONE;
        raster.DepthClipEnable = FALSE;
        psoDesc.RasterizerState = raster;

        psoDesc.DepthStencilState.DepthEnable = FALSE;
        psoDesc.DepthStencilState.StencilEnable = FALSE;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.SampleDesc.Count = 1;

        // 1. Bloom Extract PSO (outputs to HDR half-res)
        psoDesc.PS = extractBC.ToD3D12Bytecode();
        psoDesc.RTVFormats[0] = kHDRFormat;
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_bloomExtractPSO))))
        {
            return false;
        }

        // 2. Gaussian Blur PSO (outputs to HDR half-res)
        psoDesc.PS = blurBC.ToD3D12Bytecode();
        psoDesc.RTVFormats[0] = kHDRFormat;
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_gaussianBlurPSO))))
        {
            return false;
        }

        // 3. Final ACES ToneMap Composite PSO (outputs to BackBuffer / LDR RT format)
        psoDesc.PS = compBC.ToD3D12Bytecode();
        psoDesc.RTVFormats[0] = device.GetBackBufferFormat();
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_compositePSO))))
        {
            return false;
        }

        // 4. FXAA 3.11 PSO (outputs to SwapChain BackBuffer format)
        psoDesc.PS = fxaaBC.ToD3D12Bytecode();
        psoDesc.RTVFormats[0] = device.GetBackBufferFormat();
        if (!ENGINE_DX_CHECK(device.GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_fxaaPSO))))
        {
            return false;
        }

        if (!m_descriptorsAllocated)
        {
            m_hdrRTV = device.GetRTVHeap().Allocate();
            m_bloomARTV = device.GetRTVHeap().Allocate();
            m_bloomBRTV = device.GetRTVHeap().Allocate();
            m_ldrRTV = device.GetRTVHeap().Allocate();
            m_hdrSRV = device.GetSRVHeap().Allocate();
            m_bloomASRV = device.GetSRVHeap().Allocate();
            m_bloomBSRV = device.GetSRVHeap().Allocate();
            m_ldrSRV = device.GetSRVHeap().Allocate();
            m_descriptorsAllocated = true;
        }

        if (!CreateRenderTargets(device, device.GetWidth(), device.GetHeight()))
        {
            return false;
        }

        ENGINE_LOG_INFO("PostProcess", "HDR Offscreen + Bloom + Selective Monochrome + ACES + FXAA initialized.");
        return true;
    }

    void PostProcessSystem::Shutdown(System::RHI::GraphicsDevice& device)
    {
        ReleaseRenderTargets();
        if (m_descriptorsAllocated)
        {
            device.GetRTVHeap().Free(m_hdrRTV);
            device.GetRTVHeap().Free(m_bloomARTV);
            device.GetRTVHeap().Free(m_bloomBRTV);
            device.GetRTVHeap().Free(m_ldrRTV);
            device.GetSRVHeap().Free(m_hdrSRV);
            device.GetSRVHeap().Free(m_bloomASRV);
            device.GetSRVHeap().Free(m_bloomBSRV);
            device.GetSRVHeap().Free(m_ldrSRV);
            m_descriptorsAllocated = false;
        }
        m_fxaaPSO.Reset();
        m_compositePSO.Reset();
        m_gaussianBlurPSO.Reset();
        m_bloomExtractPSO.Reset();
        m_rootSignature.Reset();
    }

    bool PostProcessSystem::OnResize(System::RHI::GraphicsDevice& device, u32 width, u32 height)
    {
        if (width == 0 || height == 0 || !m_descriptorsAllocated)
        {
            return false;
        }
        ReleaseRenderTargets();
        return CreateRenderTargets(device, width, height);
    }

    bool PostProcessSystem::CreateRenderTargets(System::RHI::GraphicsDevice& device, u32 width, u32 height)
    {
        m_width = std::max<u32>(width, 1);
        m_height = std::max<u32>(height, 1);
        m_bloomWidth = std::max<u32>(m_width / 2, 1);
        m_bloomHeight = std::max<u32>(m_height / 2, 1);

        auto createRT = [&](u32 w, u32 h, DXGI_FORMAT fmt, System::RHI::ComPtr<ID3D12Resource>& outRes,
                            const System::RHI::DescriptorAllocation& rtv,
                            const System::RHI::DescriptorAllocation& srv) -> bool
        {
            D3D12_HEAP_PROPERTIES heapProps{};
            heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
            heapProps.CreationNodeMask = 1;
            heapProps.VisibleNodeMask = 1;

            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = w;
            desc.Height = h;
            desc.DepthOrArraySize = 1;
            desc.MipLevels = 1;
            desc.Format = fmt;
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
            desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

            D3D12_CLEAR_VALUE clearVal{};
            clearVal.Format = fmt;
            clearVal.Color[0] = 0.0f;
            clearVal.Color[1] = 0.0f;
            clearVal.Color[2] = 0.0f;
            clearVal.Color[3] = 1.0f;

            if (!ENGINE_DX_CHECK(device.GetDevice()->CreateCommittedResource(
                    &heapProps,
                    D3D12_HEAP_FLAG_NONE,
                    &desc,
                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                    &clearVal,
                    IID_PPV_ARGS(&outRes))))
            {
                return false;
            }

            device.GetDevice()->CreateRenderTargetView(outRes.Get(), nullptr, rtv.CPUHandle);

            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format = fmt;
            srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.Texture2D.MipLevels = 1;
            device.GetDevice()->CreateShaderResourceView(outRes.Get(), &srvDesc, srv.CPUHandle);
            return true;
        };

        if (!createRT(m_width, m_height, kHDRFormat, m_hdrSceneColor, m_hdrRTV, m_hdrSRV)) return false;
        if (!createRT(m_bloomWidth, m_bloomHeight, kHDRFormat, m_bloomA, m_bloomARTV, m_bloomASRV)) return false;
        if (!createRT(m_bloomWidth, m_bloomHeight, kHDRFormat, m_bloomB, m_bloomBRTV, m_bloomBSRV)) return false;
        if (!createRT(m_width, m_height, device.GetBackBufferFormat(), m_ldrColor, m_ldrRTV, m_ldrSRV)) return false;

        m_hdrState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_bloomAState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_bloomBState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_ldrState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        return true;
    }

    void PostProcessSystem::ReleaseRenderTargets()
    {
        m_ldrColor.Reset();
        m_bloomB.Reset();
        m_bloomA.Reset();
        m_hdrSceneColor.Reset();
    }

    void PostProcessSystem::BeginHDRScenePass(
        System::RHI::GraphicsDevice& device,
        const f32 clearColor[4])
    {
        auto* cmdList = device.GetCommandList();
        device.TransitionDepthToWrite();
        TransitionResource(cmdList, m_hdrSceneColor.Get(), m_hdrState, D3D12_RESOURCE_STATE_RENDER_TARGET);

        const D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = device.GetCurrentDSVHandle();
        cmdList->OMSetRenderTargets(1, &m_hdrRTV.CPUHandle, FALSE, &dsvHandle);
        cmdList->ClearRenderTargetView(m_hdrRTV.CPUHandle, clearColor, 0, nullptr);
        cmdList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        D3D12_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };
        D3D12_RECT scissor{ 0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height) };
        cmdList->RSSetViewports(1, &vp);
        cmdList->RSSetScissorRects(1, &scissor);
    }

    void PostProcessSystem::BindHDRRenderTarget(System::RHI::GraphicsDevice& device, bool withDepth) noexcept
    {
        auto* cmdList = device.GetCommandList();
        if (!cmdList || !m_hdrSceneColor)
        {
            return;
        }
        if (withDepth)
        {
            const D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = device.GetCurrentDSVHandle();
            cmdList->OMSetRenderTargets(1, &m_hdrRTV.CPUHandle, FALSE, &dsvHandle);
        }
        else
        {
            cmdList->OMSetRenderTargets(1, &m_hdrRTV.CPUHandle, FALSE, nullptr);
        }
    }

    void PostProcessSystem::EndHDRAndCompositeToBackBuffer(
        System::RHI::GraphicsDevice& device,
        u32& outDrawCalls,
        const D3D12_VIEWPORT* outputViewport)
    {
        auto* cmdList = device.GetCommandList();

        // Transition HDR Scene to SRV for sampling
        TransitionResource(cmdList, m_hdrSceneColor.Get(), m_hdrState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        ID3D12DescriptorHeap* heaps[] = { device.GetSRVHeap().GetNative() };
        cmdList->SetDescriptorHeaps(1, heaps);
        cmdList->SetGraphicsRootSignature(m_rootSignature.Get());
        cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        D3D12_VIEWPORT halfVP{ 0.0f, 0.0f, static_cast<float>(m_bloomWidth), static_cast<float>(m_bloomHeight), 0.0f, 1.0f };
        D3D12_RECT halfScissor{ 0, 0, static_cast<LONG>(m_bloomWidth), static_cast<LONG>(m_bloomHeight) };

        // 1. Bloom Extract: HDRScene -> BloomA (half-res)
        if (m_settings.BloomEnabled)
        {
            TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_RENDER_TARGET);
            cmdList->OMSetRenderTargets(1, &m_bloomARTV.CPUHandle, FALSE, nullptr);
            cmdList->RSSetViewports(1, &halfVP);
            cmdList->RSSetScissorRects(1, &halfScissor);

            PostProcessCBData cb{};
            cb.BloomParams = { m_settings.BloomThreshold, m_settings.BloomSoftKnee, m_settings.BloomIntensity, m_settings.Exposure };
            cb.BlurParams = { 1.0f / static_cast<float>(m_width), 1.0f / static_cast<float>(m_height), 0.0f, 0.0f };
            cmdList->SetPipelineState(m_bloomExtractPSO.Get());
            cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
            cmdList->SetGraphicsRootDescriptorTable(1, m_hdrSRV.GPUHandle);
            cmdList->SetGraphicsRootDescriptorTable(2, m_hdrSRV.GPUHandle);
            cmdList->DrawInstanced(3, 1, 0, 0);
            ++outDrawCalls;

            // 2. Multi-scale Separable Gaussian Blur (iter 0: tight halo 1.0x, iter 1: wide cinematic bloom 2.2x)
            for (int iter = 0; iter < 2; ++iter)
            {
                const float radiusScale = (iter == 0) ? 1.0f : 2.25f;
                // Horizontal: BloomA -> BloomB
                TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                TransitionResource(cmdList, m_bloomB.Get(), m_bloomBState, D3D12_RESOURCE_STATE_RENDER_TARGET);
                cmdList->OMSetRenderTargets(1, &m_bloomBRTV.CPUHandle, FALSE, nullptr);

                cb.BlurParams = { radiusScale / static_cast<float>(m_bloomWidth), 0.0f, 0.0f, 0.0f };
                cmdList->SetPipelineState(m_gaussianBlurPSO.Get());
                cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
                cmdList->SetGraphicsRootDescriptorTable(1, m_bloomASRV.GPUHandle);
                cmdList->DrawInstanced(3, 1, 0, 0);
                ++outDrawCalls;

                // Vertical: BloomB -> BloomA
                TransitionResource(cmdList, m_bloomB.Get(), m_bloomBState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_RENDER_TARGET);
                cmdList->OMSetRenderTargets(1, &m_bloomARTV.CPUHandle, FALSE, nullptr);

                cb.BlurParams = { 0.0f, radiusScale / static_cast<float>(m_bloomHeight), 0.0f, 0.0f };
                cmdList->SetGraphicsRootConstantBufferView(0, device.GetConstantBufferRing().Upload(cb));
                cmdList->SetGraphicsRootDescriptorTable(1, m_bloomBSRV.GPUHandle);
                cmdList->DrawInstanced(3, 1, 0, 0);
                ++outDrawCalls;
            }

            TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        else
        {
            TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_RENDER_TARGET);
            const f32 black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            cmdList->ClearRenderTargetView(m_bloomARTV.CPUHandle, black, 0, nullptr);
            TransitionResource(cmdList, m_bloomA.Get(), m_bloomAState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }

        // 3. Final Composite + ACES Tone Mapping (+ optional FXAA Pass) -> SwapChain BackBuffer
        const D3D12_CPU_DESCRIPTOR_HANDLE backBufferRTV = device.GetCurrentRTVHandle();
        D3D12_VIEWPORT fullVP{ 0.0f, 0.0f, static_cast<float>(m_width), static_cast<float>(m_height), 0.0f, 1.0f };
        D3D12_RECT fullScissor{ 0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height) };

        D3D12_VIEWPORT backVP = fullVP;
        D3D12_RECT backScissor = fullScissor;
        if (outputViewport && outputViewport->Width > 1.0f && outputViewport->Height > 1.0f)
        {
            // Clear outer editor dock area to clean slate so zero stale frame artifacts show around panels
            const f32 editorClear[4] = { 0.07f, 0.08f, 0.10f, 1.0f };
            cmdList->ClearRenderTargetView(backBufferRTV, editorClear, 0, nullptr);
            backVP = *outputViewport;
            backScissor.left   = std::max<LONG>(0, static_cast<LONG>(backVP.TopLeftX));
            backScissor.top    = std::max<LONG>(0, static_cast<LONG>(backVP.TopLeftY));
            backScissor.right  = std::min<LONG>(static_cast<LONG>(m_width),  static_cast<LONG>(backVP.TopLeftX + backVP.Width));
            backScissor.bottom = std::min<LONG>(static_cast<LONG>(m_height), static_cast<LONG>(backVP.TopLeftY + backVP.Height));
        }

        PostProcessCBData finalCB{};
        finalCB.BloomParams = {
            m_settings.BloomThreshold,
            m_settings.BloomSoftKnee,
            m_settings.BloomEnabled ? (m_settings.BloomIntensity + std::max(0.0f, m_settings.BloomIntensityAdd)) : 0.0f,
            m_settings.Exposure
        };
        finalCB.BlurParams = {
            1.0f / static_cast<float>(std::max<u32>(m_width, 1)),
            1.0f / static_cast<float>(std::max<u32>(m_height, 1)),
            std::clamp(m_settings.RadialBlur, 0.0f, 1.0f),
            0.0f
        };
        finalCB.GradeParams = {
            m_settings.Desaturation,
            m_settings.ChromaticAberration,
            m_settings.VignetteAdd,
            m_settings.PreserveEnergy
        };
        finalCB.VignetteColor = {
            m_settings.VignetteColorR,
            m_settings.VignetteColorG,
            m_settings.VignetteColorB,
            m_settings.FlashAmount
        };

        const bool useFXAA = m_settings.FXAAEnabled && m_fxaaPSO != nullptr && m_ldrColor != nullptr;
        if (useFXAA)
        {
            cmdList->RSSetViewports(1, &fullVP);
            cmdList->RSSetScissorRects(1, &fullScissor);
            TransitionResource(cmdList, m_ldrColor.Get(), m_ldrState, D3D12_RESOURCE_STATE_RENDER_TARGET);
            cmdList->OMSetRenderTargets(1, &m_ldrRTV.CPUHandle, FALSE, nullptr);
        }
        else
        {
            cmdList->RSSetViewports(1, &backVP);
            cmdList->RSSetScissorRects(1, &backScissor);
            cmdList->OMSetRenderTargets(1, &backBufferRTV, FALSE, nullptr);
        }

        const D3D12_GPU_VIRTUAL_ADDRESS cbAddr = device.GetConstantBufferRing().Upload(finalCB);
        cmdList->SetPipelineState(m_compositePSO.Get());
        cmdList->SetGraphicsRootConstantBufferView(0, cbAddr);
        cmdList->SetGraphicsRootDescriptorTable(1, m_hdrSRV.GPUHandle);
        cmdList->SetGraphicsRootDescriptorTable(2, m_bloomASRV.GPUHandle);
        cmdList->DrawInstanced(3, 1, 0, 0);
        ++outDrawCalls;

        if (useFXAA)
        {
            TransitionResource(cmdList, m_ldrColor.Get(), m_ldrState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            cmdList->RSSetViewports(1, &backVP);
            cmdList->RSSetScissorRects(1, &backScissor);
            cmdList->OMSetRenderTargets(1, &backBufferRTV, FALSE, nullptr);
            cmdList->SetPipelineState(m_fxaaPSO.Get());
            cmdList->SetGraphicsRootConstantBufferView(0, cbAddr);
            cmdList->SetGraphicsRootDescriptorTable(1, m_ldrSRV.GPUHandle);
            cmdList->SetGraphicsRootDescriptorTable(2, m_ldrSRV.GPUHandle);
            cmdList->DrawInstanced(3, 1, 0, 0);
            ++outDrawCalls;
        }

        // Restore full backbuffer viewport/scissor for subsequent full-window ImGui editor overlay
        cmdList->RSSetViewports(1, &fullVP);
        cmdList->RSSetScissorRects(1, &fullScissor);
    }
} // namespace Engine::Rendering
