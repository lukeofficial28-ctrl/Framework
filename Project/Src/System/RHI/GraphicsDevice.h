#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"
#include "System/RHI/DescriptorHeap.h"
#include "System/RHI/GpuBuffer.h"
#include "System/RHI/ShaderCompiler.h"

#include <array>
#include <filesystem>
#include <vector>

namespace System::RHI
{
    struct GraphicsDeviceDesc
    {
        HWND WindowHandle = nullptr;
        u32 Width = 1600;
        u32 Height = 900;
        bool VSync = true;
        std::filesystem::path ShaderLogDirectory = "UserData/Logs/ShaderCompile";
    };

    class GraphicsDevice final : public Core::NonCopyable
    {
    public:
        GraphicsDevice() = default;
        ~GraphicsDevice();

        bool Initialize(const GraphicsDeviceDesc& desc);
        void Shutdown();

        void Resize(u32 width, u32 height);

        void BeginFrame();
        void EndFrame();
        void WaitForGPU();

        [[nodiscard]] ID3D12Device* GetDevice() const noexcept { return m_device.Get(); }
        [[nodiscard]] ID3D12CommandQueue* GetCommandQueue() const noexcept { return m_commandQueue.Get(); }
        [[nodiscard]] ID3D12GraphicsCommandList* GetCommandList() const noexcept { return m_commandList.Get(); }
        [[nodiscard]] ID3D12Resource* GetCurrentBackBuffer() const noexcept { return m_backBuffers[m_frameIndex].Get(); }
        [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE GetCurrentRTVHandle() const noexcept;
        [[nodiscard]] D3D12_CPU_DESCRIPTOR_HANDLE GetCurrentDSVHandle() const noexcept;
        [[nodiscard]] DescriptorHeap& GetRTVHeap() noexcept { return m_rtvHeap; }
        [[nodiscard]] DescriptorHeap& GetDSVHeap() noexcept { return m_dsvHeap; }
        [[nodiscard]] DescriptorHeap& GetSRVHeap() noexcept { return m_srvHeap; }
        [[nodiscard]] const DescriptorHeap& GetSRVHeap() const noexcept { return m_srvHeap; }

        // Batches multiple CreateTexture2DFromRGBA8 / CreateDefaultBuffer calls into a single GPU command list & single WaitForGPU()
        void BeginTextureUploadBatch();
        void EndTextureUploadBatch();

        // Uploads immutable vertex/index buffer data into GPU VRAM (D3D12_HEAP_TYPE_DEFAULT).
        bool CreateDefaultBuffer(
            u64 sizeInBytes,
            const void* initialData,
            D3D12_RESOURCE_STATES finalState,
            ComPtr<ID3D12Resource>& outResource);

        // Uploads an RGBA8 2D texture to a DEFAULT heap resource and registers an SRV.
        // When inside BeginTextureUploadBatch/EndTextureUploadBatch, queues copy without stalling the GPU.
        bool CreateTexture2DFromRGBA8(
            u32 width,
            u32 height,
            const u8* rgbaPixels,
            ComPtr<ID3D12Resource>& outResource,
            DescriptorAllocation& outSRV,
            bool isSRGB = true);

        // Loads an image file (PNG/JPG/BMP/etc. via DirectXTex WIC) directly into a GPU Texture2D + SRV.
        bool LoadTexture2DFromFile(
            const std::filesystem::path& filePath,
            ComPtr<ID3D12Resource>& outResource,
            DescriptorAllocation& outSRV,
            bool isSRGB = false);
        [[nodiscard]] ConstantBufferRing& GetConstantBufferRing() noexcept { return m_constantBufferRing; }
        [[nodiscard]] ShaderCompiler& GetShaderCompiler() noexcept { return m_shaderCompiler; }
        [[nodiscard]] DXGI_FORMAT GetBackBufferFormat() const noexcept { return m_backBufferFormat; }
        [[nodiscard]] DXGI_FORMAT GetDepthBufferFormat() const noexcept { return m_depthBufferFormat; }
        [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GetDepthSRVGPUHandle() const noexcept { return m_depthSrvAllocation.GPUHandle; }
        void TransitionDepthToShaderResource();
        void TransitionDepthToWrite();
        [[nodiscard]] u32 GetWidth() const noexcept { return m_width; }
        [[nodiscard]] u32 GetHeight() const noexcept { return m_height; }
        [[nodiscard]] u32 GetCurrentFrameIndex() const noexcept { return m_frameIndex; }
        [[nodiscard]] bool IsVSyncEnabled() const noexcept { return m_vsync; }
        void SetVSyncEnabled(bool enabled) noexcept { m_vsync = enabled; }
        [[nodiscard]] bool IsTearingSupported() const noexcept { return m_tearingSupported; }
        [[nodiscard]] const std::string& GetAdapterName() const noexcept { return m_adapterName; }
        [[nodiscard]] bool QueryLocalVramInfo(u64& outUsageBytes, u64& outBudgetBytes) const noexcept;

    private:
        bool CreateBackBufferViews();
        void ReleaseBackBuffers();
        bool CreateDepthStencilBuffer();
        void ReleaseDepthStencilBuffer();
        void MoveToNextFrame();

        ComPtr<IDXGIFactory6> m_factory;
        ComPtr<IDXGIAdapter3> m_adapter;
        ComPtr<ID3D12Device> m_device;
        ComPtr<ID3D12CommandQueue> m_commandQueue;
        ComPtr<IDXGISwapChain3> m_swapChain;
        ComPtr<ID3D12GraphicsCommandList> m_commandList;

        std::array<ComPtr<ID3D12CommandAllocator>, kFrameCount> m_commandAllocators;
        std::array<ComPtr<ID3D12Resource>, kFrameCount> m_backBuffers;
        std::array<DescriptorAllocation, kFrameCount> m_rtvAllocations;
        std::array<u64, kFrameCount> m_fenceValues{};

        ComPtr<ID3D12Resource> m_depthStencilBuffer;
        DescriptorAllocation m_dsvAllocation{};
        DescriptorAllocation m_depthSrvAllocation{};
        D3D12_RESOURCE_STATES m_depthState = D3D12_RESOURCE_STATE_DEPTH_WRITE;

        ComPtr<ID3D12Fence> m_fence;
        HANDLE m_fenceEvent = nullptr;
        u64 m_nextFenceValue = 1;
        u32 m_frameIndex = 0;

        DescriptorHeap m_rtvHeap;
        DescriptorHeap m_dsvHeap;
        DescriptorHeap m_srvHeap;
        ConstantBufferRing m_constantBufferRing;
        ShaderCompiler m_shaderCompiler;

        DXGI_FORMAT m_backBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
        DXGI_FORMAT m_depthBufferFormat = DXGI_FORMAT_D32_FLOAT;
        u32 m_width = 0;
        u32 m_height = 0;
        bool m_vsync = true;
        bool m_tearingSupported = false;
        std::string m_adapterName;
        bool m_initialized = false;

        // Batched texture upload state (eliminates per-texture WaitForGPU stalls during preload)
        u32 m_texBatchDepth = 0;
        u32 m_texBatchCount = 0;
        ComPtr<ID3D12CommandAllocator> m_texBatchAllocator;
        ComPtr<ID3D12GraphicsCommandList> m_texBatchList;
        std::vector<ComPtr<ID3D12Resource>> m_texBatchStaging;
    };
} // namespace System::RHI

