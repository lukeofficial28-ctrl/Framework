#include "System/RHI/DescriptorHeap.h"

namespace System::RHI
{
    bool DescriptorHeap::Initialize(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, u32 capacity, bool shaderVisible)
    {
        if (!device || capacity == 0)
        {
            return false;
        }

        m_capacity = capacity;
        m_shaderVisible = shaderVisible;
        m_nextIndex = 0;
        m_allocatedCount = 0;
        m_freeList.clear();

        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = type;
        desc.NumDescriptors = capacity;
        desc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        desc.NodeMask = 0;

        if (!ENGINE_DX_CHECK(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&m_heap))))
        {
            return false;
        }

        m_descriptorSize = device->GetDescriptorHandleIncrementSize(type);
        m_cpuStart = m_heap->GetCPUDescriptorHandleForHeapStart();
        if (shaderVisible)
        {
            m_gpuStart = m_heap->GetGPUDescriptorHandleForHeapStart();
        }
        else
        {
            m_gpuStart.ptr = 0;
        }

        return true;
    }

    void DescriptorHeap::Shutdown()
    {
        std::scoped_lock lock(m_mutex);
        m_heap.Reset();
        m_freeList.clear();
        m_capacity = 0;
        m_nextIndex = 0;
        m_allocatedCount = 0;
    }

    DescriptorAllocation DescriptorHeap::Allocate()
    {
        std::scoped_lock lock(m_mutex);
        u32 index = kInvalidIndex;
        if (!m_freeList.empty())
        {
            index = m_freeList.back();
            m_freeList.pop_back();
        }
        else if (m_nextIndex < m_capacity)
        {
            index = m_nextIndex++;
        }
        else
        {
            ENGINE_LOG_ERROR("D3D12", "DescriptorHeap capacity exhausted.");
            return {};
        }

        ++m_allocatedCount;
        return GetAt(index);
    }

    void DescriptorHeap::Free(u32 index)
    {
        if (index == kInvalidIndex)
        {
            return;
        }
        std::scoped_lock lock(m_mutex);
        m_freeList.push_back(index);
        if (m_allocatedCount > 0)
        {
            --m_allocatedCount;
        }
    }

    void DescriptorHeap::Free(const DescriptorAllocation& allocation)
    {
        Free(allocation.Index);
    }

    DescriptorAllocation DescriptorHeap::GetAt(u32 index) const noexcept
    {
        DescriptorAllocation alloc{};
        if (index >= m_capacity)
        {
            return alloc;
        }

        alloc.Index = index;
        alloc.CPUHandle.ptr = m_cpuStart.ptr + static_cast<SIZE_T>(index) * m_descriptorSize;
        if (m_shaderVisible)
        {
            alloc.GPUHandle.ptr = m_gpuStart.ptr + static_cast<UINT64>(index) * m_descriptorSize;
        }
        return alloc;
    }
} // namespace System::RHI
