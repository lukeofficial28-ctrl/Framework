#include "System/RHI/GraphicsDevice.h"
#include "System/Core/Logger.h"

#include <DirectXTex.h>
#include <objbase.h>
#include <cstring>

namespace System::RHI
{
    namespace
    {
        std::string WideToUtf8(const wchar_t* wideStr)
        {
            if (!wideStr || wideStr[0] == L'\0')
            {
                return {};
            }
            const int len = ::WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, nullptr, 0, nullptr, nullptr);
            if (len <= 1)
            {
                return {};
            }
            std::string out(static_cast<std::size_t>(len - 1), '\0');
            ::WideCharToMultiByte(CP_UTF8, 0, wideStr, -1, out.data(), len, nullptr, nullptr);
            return out;
        }
    } // namespace

    GraphicsDevice::~GraphicsDevice()
    {
        Shutdown();
    }

    bool GraphicsDevice::Initialize(const GraphicsDeviceDesc& desc)
    {
        if (!desc.WindowHandle || desc.Width == 0 || desc.Height == 0)
        {
            ENGINE_LOG_ERROR("D3D12", "Invalid GraphicsDeviceDesc.");
            return false;
        }

        m_width = desc.Width;
        m_height = desc.Height;
        m_vsync = desc.VSync;

        UINT dxgiFactoryFlags = 0;
#if ENABLE_D3D12_DEBUG_LAYER
        {
            ComPtr<ID3D12Debug> debugController;
            if (SUCCEEDED(::D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
            {
                debugController->EnableDebugLayer();
                dxgiFactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
                ENGINE_LOG_INFO("D3D12", "D3D12 Debug Layer enabled.");
            }
            else
            {
                ENGINE_LOG_WARN("D3D12", "D3D12 Debug Layer not available on this machine.");
            }
        }
#endif

        if (!ENGINE_DX_CHECK(::CreateDXGIFactory2(dxgiFactoryFlags, IID_PPV_ARGS(&m_factory))))
        {
            return false;
        }

        BOOL allowTearing = FALSE;
        if (SUCCEEDED(m_factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))))
        {
            m_tearingSupported = (allowTearing == TRUE);
        }

        ComPtr<IDXGIAdapter1> selectedAdapter;
        for (UINT idx = 0;
             m_factory->EnumAdapterByGpuPreference(idx, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&selectedAdapter)) != DXGI_ERROR_NOT_FOUND;
             ++idx)
        {
            DXGI_ADAPTER_DESC1 adapterDesc{};
            selectedAdapter->GetDesc1(&adapterDesc);
            if (adapterDesc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
            {
                selectedAdapter.Reset();
                continue;
            }
            if (SUCCEEDED(::D3D12CreateDevice(selectedAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&m_device))))
            {
                selectedAdapter.As(&m_adapter);
                m_adapterName = WideToUtf8(adapterDesc.Description);
                break;
            }
            selectedAdapter.Reset();
        }

        if (!m_device)
        {
            ComPtr<IDXGIAdapter> warpAdapter;
            if (!ENGINE_DX_CHECK(m_factory->EnumWarpAdapter(IID_PPV_ARGS(&warpAdapter))))
            {
                return false;
            }
            if (!ENGINE_DX_CHECK(::D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&m_device))))
            {
                return false;
            }
            m_adapterName = "Microsoft Basic Render Driver (WARP)";
            ENGINE_LOG_WARN("D3D12", "Falling back to WARP software adapter.");
        }

        ENGINE_LOG_INFO("D3D12", "Selected GPU Adapter: " + m_adapterName);

#if ENABLE_D3D12_DEBUG_LAYER
        {
            ComPtr<ID3D12InfoQueue> infoQueue;
            if (SUCCEEDED(m_device.As(&infoQueue)))
            {
                infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
                infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
            }
        }
#endif

        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        if (!ENGINE_DX_CHECK(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_commandQueue))))
        {
            return false;
        }

        DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
        swapChainDesc.Width = m_width;
        swapChainDesc.Height = m_height;
        swapChainDesc.Format = m_backBufferFormat;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.BufferCount = kFrameCount;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapChainDesc.Flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

        ComPtr<IDXGISwapChain1> swapChain1;
        if (!ENGINE_DX_CHECK(m_factory->CreateSwapChainForHwnd(
                m_commandQueue.Get(),
                desc.WindowHandle,
                &swapChainDesc,
                nullptr,
                nullptr,
                &swapChain1)))
        {
            return false;
        }

        m_factory->MakeWindowAssociation(desc.WindowHandle, DXGI_MWA_NO_ALT_ENTER);

        if (!ENGINE_DX_CHECK(swapChain1.As(&m_swapChain)))
        {
            return false;
        }

        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

        if (!m_rtvHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 64, false))
        {
            return false;
        }
        if (!m_dsvHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 16, false))
        {
            return false;
        }
        if (!m_srvHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4096, true))
        {
            return false;
        }

        m_dsvAllocation = m_dsvHeap.Allocate();
        m_depthSrvAllocation = m_srvHeap.Allocate();

        for (u32 i = 0; i < kFrameCount; ++i)
        {
            m_rtvAllocations[i] = m_rtvHeap.Allocate();
            if (!ENGINE_DX_CHECK(m_device->CreateCommandAllocator(
                    D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_commandAllocators[i]))))
            {
                return false;
            }
        }

        if (!CreateBackBufferViews())
        {
            return false;
        }
        if (!CreateDepthStencilBuffer())
        {
            return false;
        }

        // 4 MB per frame constant buffer ring (total 12 MB across 3 frames in flight, ample for 128-bone skinning CBs)
        if (!m_constantBufferRing.Initialize(m_device.Get(), 4u * 1024u * 1024u, kFrameCount))
        {
            return false;
        }

        if (!ENGINE_DX_CHECK(m_device->CreateCommandList(
                0,
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                m_commandAllocators[m_frameIndex].Get(),
                nullptr,
                IID_PPV_ARGS(&m_commandList))))
        {
            return false;
        }
        m_commandList->Close();

        if (!ENGINE_DX_CHECK(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence))))
        {
            return false;
        }
        m_fenceEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!m_fenceEvent)
        {
            ENGINE_LOG_ERROR("D3D12", "Failed to create Fence Win32 event.");
            return false;
        }
        m_fenceValues.fill(0);
        m_nextFenceValue = 1;

        if (!m_shaderCompiler.Initialize(desc.ShaderLogDirectory))
        {
            return false;
        }

        ENGINE_LOG_INFO("D3D12", "Depth Stencil Buffer (D32_FLOAT) and ConstantBufferRing initialized.");
        m_initialized = true;
        return true;
    }

    void GraphicsDevice::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        WaitForGPU();

        m_texBatchStaging.clear();
        m_texBatchList.Reset();
        m_texBatchAllocator.Reset();
        m_texBatchDepth = 0;
        m_texBatchCount = 0;

        m_shaderCompiler.Shutdown();
        m_constantBufferRing.Shutdown();
        ReleaseDepthStencilBuffer();
        ReleaseBackBuffers();

        if (m_fenceEvent)
        {
            ::CloseHandle(m_fenceEvent);
            m_fenceEvent = nullptr;
        }

        m_fence.Reset();
        m_commandList.Reset();
        for (auto& alloc : m_commandAllocators)
        {
            alloc.Reset();
        }
        m_srvHeap.Shutdown();
        m_dsvHeap.Shutdown();
        m_rtvHeap.Shutdown();
        m_swapChain.Reset();
        m_commandQueue.Reset();
        m_device.Reset();
        m_adapter.Reset();
        m_factory.Reset();
        m_initialized = false;
    }

    void GraphicsDevice::Resize(u32 width, u32 height)
    {
        if (!m_initialized || width == 0 || height == 0)
        {
            return;
        }

        WaitForGPU();
        ReleaseDepthStencilBuffer();
        ReleaseBackBuffers();

        const UINT flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        if (!ENGINE_DX_CHECK(m_swapChain->ResizeBuffers(kFrameCount, width, height, m_backBufferFormat, flags)))
        {
            return;
        }

        m_width = width;
        m_height = height;
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        CreateBackBufferViews();
        CreateDepthStencilBuffer();
    }

    void GraphicsDevice::BeginFrame()
    {
        m_constantBufferRing.ResetFrame(m_frameIndex);

        auto* allocator = m_commandAllocators[m_frameIndex].Get();
        allocator->Reset();
        m_commandList->Reset(allocator, nullptr);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_backBuffers[m_frameIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        m_commandList->ResourceBarrier(1, &barrier);

        const D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = GetCurrentRTVHandle();
        const D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = GetCurrentDSVHandle();
        m_commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);

        D3D12_VIEWPORT viewport{};
        viewport.TopLeftX = 0.0f;
        viewport.TopLeftY = 0.0f;
        viewport.Width = static_cast<float>(m_width);
        viewport.Height = static_cast<float>(m_height);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;

        D3D12_RECT scissor{ 0, 0, static_cast<LONG>(m_width), static_cast<LONG>(m_height) };
        m_commandList->RSSetViewports(1, &viewport);
        m_commandList->RSSetScissorRects(1, &scissor);
    }

    void GraphicsDevice::EndFrame()
    {
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_backBuffers[m_frameIndex].Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        m_commandList->ResourceBarrier(1, &barrier);

        m_commandList->Close();
        ID3D12CommandList* lists[] = { m_commandList.Get() };
        m_commandQueue->ExecuteCommandLists(1, lists);

        const UINT syncInterval = m_vsync ? 1 : 0;
        const UINT presentFlags = (!m_vsync && m_tearingSupported) ? DXGI_PRESENT_ALLOW_TEARING : 0;
        m_swapChain->Present(syncInterval, presentFlags);

        MoveToNextFrame();
    }

    void GraphicsDevice::WaitForGPU()
    {
        if (!m_commandQueue || !m_fence || !m_fenceEvent)
        {
            return;
        }

        const u64 fenceValue = m_nextFenceValue++;
        if (SUCCEEDED(m_commandQueue->Signal(m_fence.Get(), fenceValue)))
        {
            if (m_fence->GetCompletedValue() < fenceValue)
            {
                m_fence->SetEventOnCompletion(fenceValue, m_fenceEvent);
                ::WaitForSingleObject(m_fenceEvent, INFINITE);
            }
        }
        m_fenceValues.fill(fenceValue);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE GraphicsDevice::GetCurrentRTVHandle() const noexcept
    {
        return m_rtvAllocations[m_frameIndex].CPUHandle;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE GraphicsDevice::GetCurrentDSVHandle() const noexcept
    {
        return m_dsvAllocation.CPUHandle;
    }

    void GraphicsDevice::TransitionDepthToShaderResource()
    {
        if (!m_depthStencilBuffer || !m_commandList || m_depthState == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
        {
            return;
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_depthStencilBuffer.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = m_depthState;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_commandList->ResourceBarrier(1, &barrier);
        m_depthState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    }

    void GraphicsDevice::TransitionDepthToWrite()
    {
        if (!m_depthStencilBuffer || !m_commandList || m_depthState == D3D12_RESOURCE_STATE_DEPTH_WRITE)
        {
            return;
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = m_depthStencilBuffer.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = m_depthState;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        m_commandList->ResourceBarrier(1, &barrier);
        m_depthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    }

    bool GraphicsDevice::QueryLocalVramInfo(u64& outUsageBytes, u64& outBudgetBytes) const noexcept
    {
        outUsageBytes = 0;
        outBudgetBytes = 0;
        if (!m_adapter)
        {
            return false;
        }
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(m_adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
        {
            outUsageBytes = info.CurrentUsage;
            outBudgetBytes = info.Budget;
            return true;
        }
        return false;
    }

    bool GraphicsDevice::CreateBackBufferViews()
    {
        for (u32 i = 0; i < kFrameCount; ++i)
        {
            if (!ENGINE_DX_CHECK(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_backBuffers[i]))))
            {
                return false;
            }
            m_device->CreateRenderTargetView(m_backBuffers[i].Get(), nullptr, m_rtvAllocations[i].CPUHandle);
        }
        return true;
    }

    void GraphicsDevice::ReleaseBackBuffers()
    {
        for (auto& buffer : m_backBuffers)
        {
            buffer.Reset();
        }
    }

    bool GraphicsDevice::CreateDepthStencilBuffer()
    {
        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC depthDesc{};
        depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        depthDesc.Alignment = 0;
        depthDesc.Width = m_width;
        depthDesc.Height = m_height;
        depthDesc.DepthOrArraySize = 1;
        depthDesc.MipLevels = 1;
        depthDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        depthDesc.SampleDesc.Count = 1;
        depthDesc.SampleDesc.Quality = 0;
        depthDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE clearValue{};
        clearValue.Format = m_depthBufferFormat;
        clearValue.DepthStencil.Depth = 1.0f;
        clearValue.DepthStencil.Stencil = 0;

        if (!ENGINE_DX_CHECK(m_device->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &depthDesc,
                D3D12_RESOURCE_STATE_DEPTH_WRITE,
                &clearValue,
                IID_PPV_ARGS(&m_depthStencilBuffer))))
        {
            return false;
        }
        m_depthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;

        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
        dsvDesc.Format = m_depthBufferFormat;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        dsvDesc.Flags = D3D12_DSV_FLAG_NONE;
        dsvDesc.Texture2D.MipSlice = 0;

        m_device->CreateDepthStencilView(m_depthStencilBuffer.Get(), &dsvDesc, m_dsvAllocation.CPUHandle);

        if (m_depthSrvAllocation.IsValid())
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
            srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srvDesc.Texture2D.MipLevels = 1;
            m_device->CreateShaderResourceView(m_depthStencilBuffer.Get(), &srvDesc, m_depthSrvAllocation.CPUHandle);
        }
        return true;
    }

    void GraphicsDevice::ReleaseDepthStencilBuffer()
    {
        m_depthStencilBuffer.Reset();
    }

    void GraphicsDevice::MoveToNextFrame()
    {
        const u64 signalValue = m_nextFenceValue++;
        m_commandQueue->Signal(m_fence.Get(), signalValue);
        m_fenceValues[m_frameIndex] = signalValue;

        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        const u64 expectedValue = m_fenceValues[m_frameIndex];
        if (m_fence->GetCompletedValue() < expectedValue)
        {
            m_fence->SetEventOnCompletion(expectedValue, m_fenceEvent);
            ::WaitForSingleObject(m_fenceEvent, INFINITE);
        }
    }

    void GraphicsDevice::BeginTextureUploadBatch()
    {
        if (!m_device || !m_commandQueue)
        {
            return;
        }
        ++m_texBatchDepth;
        if (m_texBatchDepth == 1)
        {
            m_texBatchCount = 0;
            m_texBatchStaging.clear();
            if (!m_texBatchAllocator)
            {
                if (!ENGINE_DX_CHECK(m_device->CreateCommandAllocator(
                        D3D12_COMMAND_LIST_TYPE_DIRECT,
                        IID_PPV_ARGS(&m_texBatchAllocator))))
                {
                    m_texBatchDepth = 0;
                    return;
                }
            }
            else
            {
                m_texBatchAllocator->Reset();
            }

            if (!m_texBatchList)
            {
                if (!ENGINE_DX_CHECK(m_device->CreateCommandList(
                        0,
                        D3D12_COMMAND_LIST_TYPE_DIRECT,
                        m_texBatchAllocator.Get(),
                        nullptr,
                        IID_PPV_ARGS(&m_texBatchList))))
                {
                    m_texBatchDepth = 0;
                    return;
                }
            }
            else
            {
                m_texBatchList->Reset(m_texBatchAllocator.Get(), nullptr);
            }
        }
    }

    void GraphicsDevice::EndTextureUploadBatch()
    {
        if (m_texBatchDepth == 0)
        {
            return;
        }
        --m_texBatchDepth;
        if (m_texBatchDepth == 0 && m_texBatchList)
        {
            m_texBatchList->Close();
            if (m_texBatchCount > 0 && m_commandQueue)
            {
                ID3D12CommandList* lists[] = { m_texBatchList.Get() };
                m_commandQueue->ExecuteCommandLists(1, lists);
                WaitForGPU();
            }
            m_texBatchStaging.clear();
            m_texBatchCount = 0;
        }
    }

    bool GraphicsDevice::CreateDefaultBuffer(
        u64 sizeInBytes,
        const void* initialData,
        D3D12_RESOURCE_STATES finalState,
        ComPtr<ID3D12Resource>& outResource)
    {
        if (!m_device || !m_commandQueue || sizeInBytes == 0 || !initialData)
        {
            return false;
        }

        D3D12_HEAP_PROPERTIES defaultHeap{};
        defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeap.CreationNodeMask = 1;
        defaultHeap.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC bufDesc{};
        bufDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bufDesc.Width = sizeInBytes;
        bufDesc.Height = 1;
        bufDesc.DepthOrArraySize = 1;
        bufDesc.MipLevels = 1;
        bufDesc.Format = DXGI_FORMAT_UNKNOWN;
        bufDesc.SampleDesc.Count = 1;
        bufDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        bufDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        if (!ENGINE_DX_CHECK(m_device->CreateCommittedResource(
                &defaultHeap,
                D3D12_HEAP_FLAG_NONE,
                &bufDesc,
                D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,
                IID_PPV_ARGS(&outResource))))
        {
            return false;
        }

        D3D12_HEAP_PROPERTIES uploadHeap{};
        uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
        uploadHeap.CreationNodeMask = 1;
        uploadHeap.VisibleNodeMask = 1;

        ComPtr<ID3D12Resource> stagingBuffer;
        if (!ENGINE_DX_CHECK(m_device->CreateCommittedResource(
                &uploadHeap,
                D3D12_HEAP_FLAG_NONE,
                &bufDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(&stagingBuffer))))
        {
            outResource.Reset();
            return false;
        }

        void* mapped = nullptr;
        D3D12_RANGE readRange{ 0, 0 };
        if (!ENGINE_DX_CHECK(stagingBuffer->Map(0, &readRange, &mapped)))
        {
            outResource.Reset();
            return false;
        }
        std::memcpy(mapped, initialData, static_cast<std::size_t>(sizeInBytes));
        stagingBuffer->Unmap(0, nullptr);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = outResource.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = finalState;

        if (m_texBatchDepth > 0 && m_texBatchList)
        {
            m_texBatchList->CopyBufferRegion(outResource.Get(), 0, stagingBuffer.Get(), 0, sizeInBytes);
            m_texBatchList->ResourceBarrier(1, &barrier);
            m_texBatchStaging.push_back(std::move(stagingBuffer));
            ++m_texBatchCount;
        }
        else
        {
            ComPtr<ID3D12CommandAllocator> copyAlloc;
            ComPtr<ID3D12GraphicsCommandList> copyList;
            if (!ENGINE_DX_CHECK(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&copyAlloc))) ||
                !ENGINE_DX_CHECK(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, copyAlloc.Get(), nullptr, IID_PPV_ARGS(&copyList))))
            {
                outResource.Reset();
                return false;
            }
            copyList->CopyBufferRegion(outResource.Get(), 0, stagingBuffer.Get(), 0, sizeInBytes);
            copyList->ResourceBarrier(1, &barrier);
            copyList->Close();

            ID3D12CommandList* lists[] = { copyList.Get() };
            m_commandQueue->ExecuteCommandLists(1, lists);
            WaitForGPU();
        }

        return true;
    }

    bool GraphicsDevice::CreateTexture2DFromRGBA8(
        u32 width,
        u32 height,
        const u8* rgbaPixels,
        ComPtr<ID3D12Resource>& outResource,
        DescriptorAllocation& outSRV,
        bool isSRGB)
    {
        if (!m_device || !m_commandQueue || width == 0 || height == 0 || !rgbaPixels)
        {
            return false;
        }

        // 1. Create DEFAULT heap texture
        D3D12_HEAP_PROPERTIES defaultHeap{};
        defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
        defaultHeap.CreationNodeMask = 1;
        defaultHeap.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC texDesc{};
        texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        texDesc.Width = width;
        texDesc.Height = height;
        texDesc.DepthOrArraySize = 1;
        texDesc.MipLevels = 1;
        texDesc.Format = isSRGB ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        texDesc.SampleDesc.Count = 1;
        texDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        texDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        if (!ENGINE_DX_CHECK(m_device->CreateCommittedResource(
                &defaultHeap,
                D3D12_HEAP_FLAG_NONE,
                &texDesc,
                D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,
                IID_PPV_ARGS(&outResource))))
        {
            return false;
        }

        // 2. Query footprint and create temporary UPLOAD buffer
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
        UINT numRows = 0;
        UINT64 rowSizeInBytes = 0;
        UINT64 totalBytes = 0;
        m_device->GetCopyableFootprints(&texDesc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);

        D3D12_HEAP_PROPERTIES uploadHeap{};
        uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
        uploadHeap.CreationNodeMask = 1;
        uploadHeap.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC uploadDesc{};
        uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        uploadDesc.Width = totalBytes;
        uploadDesc.Height = 1;
        uploadDesc.DepthOrArraySize = 1;
        uploadDesc.MipLevels = 1;
        uploadDesc.Format = DXGI_FORMAT_UNKNOWN;
        uploadDesc.SampleDesc.Count = 1;
        uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        ComPtr<ID3D12Resource> uploadBuffer;
        if (!ENGINE_DX_CHECK(m_device->CreateCommittedResource(
                &uploadHeap,
                D3D12_HEAP_FLAG_NONE,
                &uploadDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(&uploadBuffer))))
        {
            outResource.Reset();
            return false;
        }

        u8* mapped = nullptr;
        D3D12_RANGE readRange{ 0, 0 };
        if (!ENGINE_DX_CHECK(uploadBuffer->Map(0, &readRange, reinterpret_cast<void**>(&mapped))))
        {
            outResource.Reset();
            return false;
        }

        const u64 srcRowPitch = static_cast<u64>(width) * 4u;
        for (u32 row = 0; row < height; ++row)
        {
            std::memcpy(
                mapped + footprint.Offset + static_cast<u64>(row) * footprint.Footprint.RowPitch,
                rgbaPixels + static_cast<u64>(row) * srcRowPitch,
                static_cast<std::size_t>(srcRowPitch));
        }
        uploadBuffer->Unmap(0, nullptr);

        // 3. Record into active batch OR execute one-shot copy command list
        D3D12_TEXTURE_COPY_LOCATION dstLoc{};
        dstLoc.pResource = outResource.Get();
        dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dstLoc.SubresourceIndex = 0;

        D3D12_TEXTURE_COPY_LOCATION srcLoc{};
        srcLoc.pResource = uploadBuffer.Get();
        srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        srcLoc.PlacedFootprint = footprint;

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = outResource.Get();
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

        if (m_texBatchDepth > 0 && m_texBatchList)
        {
            m_texBatchList->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
            m_texBatchList->ResourceBarrier(1, &barrier);
            m_texBatchStaging.push_back(std::move(uploadBuffer));
            ++m_texBatchCount;
        }
        else
        {
            ComPtr<ID3D12CommandAllocator> copyAlloc;
            ComPtr<ID3D12GraphicsCommandList> copyList;
            if (!ENGINE_DX_CHECK(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&copyAlloc))) ||
                !ENGINE_DX_CHECK(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, copyAlloc.Get(), nullptr, IID_PPV_ARGS(&copyList))))
            {
                outResource.Reset();
                return false;
            }
            copyList->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);
            copyList->ResourceBarrier(1, &barrier);
            copyList->Close();

            ID3D12CommandList* lists[] = { copyList.Get() };
            m_commandQueue->ExecuteCommandLists(1, lists);
            WaitForGPU();
        }

        // 4. Create SRV in shader-visible heap
        outSRV = m_srvHeap.Allocate();
        if (!outSRV.IsValid())
        {
            outResource.Reset();
            return false;
        }

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = texDesc.Format;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        m_device->CreateShaderResourceView(outResource.Get(), &srvDesc, outSRV.CPUHandle);

        return true;
    }

    bool GraphicsDevice::LoadTexture2DFromFile(
        const std::filesystem::path& filePath,
        ComPtr<ID3D12Resource>& outResource,
        DescriptorAllocation& outSRV,
        bool isSRGB)
    {
        if (!m_device || !std::filesystem::exists(filePath))
        {
            return false;
        }

        // Ensure COM is initialized on this thread for WIC image decoding
        (void)::CoInitializeEx(nullptr, COINIT_MULTITHREADED);

        DirectX::TexMetadata meta{};
        DirectX::ScratchImage rawImg;
        const HRESULT hrLoad = DirectX::LoadFromWICFile(
            filePath.c_str(),
            DirectX::WIC_FLAGS_FORCE_RGB,
            &meta,
            rawImg);
        if (FAILED(hrLoad))
        {
            ENGINE_LOG_WARN("Graphics", "Failed to load WIC image: " + filePath.string());
            return false;
        }

        const DirectX::Image* img = rawImg.GetImage(0, 0, 0);
        DirectX::ScratchImage converted;
        if (!img)
        {
            return false;
        }

        if (img->format != DXGI_FORMAT_R8G8B8A8_UNORM)
        {
            if (FAILED(DirectX::Convert(
                    *img,
                    DXGI_FORMAT_R8G8B8A8_UNORM,
                    DirectX::TEX_FILTER_DEFAULT,
                    DirectX::TEX_THRESHOLD_DEFAULT,
                    converted)))
            {
                return false;
            }
            img = converted.GetImage(0, 0, 0);
            if (!img)
            {
                return false;
            }
        }

        const u32 w = static_cast<u32>(img->width);
        const u32 h = static_cast<u32>(img->height);
        if (img->rowPitch == static_cast<std::size_t>(w) * 4u)
        {
            return CreateTexture2DFromRGBA8(w, h, img->pixels, outResource, outSRV, isSRGB);
        }

        std::vector<u8> packed(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u);
        for (u32 y = 0; y < h; ++y)
        {
            std::memcpy(
                packed.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * 4u,
                img->pixels + static_cast<std::size_t>(y) * img->rowPitch,
                static_cast<std::size_t>(w) * 4u);
        }
        return CreateTexture2DFromRGBA8(w, h, packed.data(), outResource, outSRV, isSRGB);
    }
} // namespace System::RHI
