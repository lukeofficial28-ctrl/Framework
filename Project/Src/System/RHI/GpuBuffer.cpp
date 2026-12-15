#include "System/RHI/GpuBuffer.h"
#include "System/Core/Logger.h"

namespace System::RHI
{
    namespace
    {
        [[nodiscard]] constexpr u64 AlignUp(u64 value, u64 alignment) noexcept
        {
            return (value + alignment - 1) & ~(alignment - 1);
        }
    } // namespace

    bool GPUBuffer::CreateUploadBuffer(ID3D12Device* device, u64 sizeInBytes, const void* initialData)
    {
        Shutdown();
        if (!device || sizeInBytes == 0)
        {
            return false;
        }

        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
        heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resDesc.Alignment = 0;
        resDesc.Width = sizeInBytes;
        resDesc.Height = 1;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.Format = DXGI_FORMAT_UNKNOWN;
        resDesc.SampleDesc.Count = 1;
        resDesc.SampleDesc.Quality = 0;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        resDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        if (!ENGINE_DX_CHECK(device->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &resDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(&m_resource))))
        {
            return false;
        }

        m_sizeInBytes = sizeInBytes;

        if (initialData)
        {
            void* mapped = nullptr;
            D3D12_RANGE readRange{ 0, 0 };
            if (!ENGINE_DX_CHECK(m_resource->Map(0, &readRange, &mapped)))
            {
                Shutdown();
                return false;
            }
            std::memcpy(mapped, initialData, static_cast<std::size_t>(sizeInBytes));
            m_resource->Unmap(0, nullptr);
        }

        return true;
    }

    void GPUBuffer::AdoptResource(ComPtr<ID3D12Resource> resource, u64 sizeInBytes) noexcept
    {
        Shutdown();
        m_resource = std::move(resource);
        m_sizeInBytes = sizeInBytes;
    }

    void GPUBuffer::Shutdown()
    {
        m_resource.Reset();
        m_sizeInBytes = 0;
    }

    ConstantBufferRing::~ConstantBufferRing()
    {
        Shutdown();
    }

    bool ConstantBufferRing::Initialize(ID3D12Device* device, u64 bytesPerFrame, u32 frameCount)
    {
        Shutdown();
        if (!device || bytesPerFrame == 0 || frameCount == 0)
        {
            return false;
        }

        m_bytesPerFrame = AlignUp(bytesPerFrame, kAlignment);
        m_frameCount = frameCount;
        const u64 totalBytes = m_bytesPerFrame * static_cast<u64>(m_frameCount);

        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        heapProps.CreationNodeMask = 1;
        heapProps.VisibleNodeMask = 1;

        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resDesc.Width = totalBytes;
        resDesc.Height = 1;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.Format = DXGI_FORMAT_UNKNOWN;
        resDesc.SampleDesc.Count = 1;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        resDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

        if (!ENGINE_DX_CHECK(device->CreateCommittedResource(
                &heapProps,
                D3D12_HEAP_FLAG_NONE,
                &resDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(&m_buffer))))
        {
            return false;
        }

        D3D12_RANGE readRange{ 0, 0 };
        void* mapped = nullptr;
        if (!ENGINE_DX_CHECK(m_buffer->Map(0, &readRange, &mapped)))
        {
            Shutdown();
            return false;
        }

        m_mappedBase = static_cast<u8*>(mapped);
        m_gpuBase = m_buffer->GetGPUVirtualAddress();
        m_currentFrameIndex = 0;
        m_currentOffset = 0;
        return true;
    }

    void ConstantBufferRing::Shutdown()
    {
        if (m_buffer && m_mappedBase)
        {
            m_buffer->Unmap(0, nullptr);
        }
        m_buffer.Reset();
        m_mappedBase = nullptr;
        m_gpuBase = 0;
        m_bytesPerFrame = 0;
        m_frameCount = 0;
        m_currentFrameIndex = 0;
        m_currentOffset = 0;
    }

    void ConstantBufferRing::ResetFrame(u32 frameIndex) noexcept
    {
        m_currentFrameIndex = (m_frameCount > 0) ? (frameIndex % m_frameCount) : 0;
        m_currentOffset = 0;
    }

    ConstantBufferAllocation ConstantBufferRing::Allocate(u64 sizeInBytes)
    {
        ConstantBufferAllocation result{};
        if (!m_mappedBase || sizeInBytes == 0)
        {
            return result;
        }

        const u64 alignedSize = AlignUp(sizeInBytes, kAlignment);
        if (m_currentOffset + alignedSize > m_bytesPerFrame)
        {
            ENGINE_LOG_ERROR("D3D12", "ConstantBufferRing capacity exceeded for current frame.");
            return result;
        }

        const u64 frameOffset = static_cast<u64>(m_currentFrameIndex) * m_bytesPerFrame + m_currentOffset;
        result.CPUPtr = m_mappedBase + frameOffset;
        result.GPUAddress = m_gpuBase + frameOffset;
        result.SizeInBytes = alignedSize;
        m_currentOffset += alignedSize;
        return result;
    }
} // namespace System::RHI
