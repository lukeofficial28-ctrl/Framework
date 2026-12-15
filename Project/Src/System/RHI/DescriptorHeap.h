#pragma once

#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"

#include <mutex>
#include <vector>

namespace System::RHI
{
    struct DescriptorAllocation
    {
        D3D12_CPU_DESCRIPTOR_HANDLE CPUHandle{};
        D3D12_GPU_DESCRIPTOR_HANDLE GPUHandle{};
        u32 Index = kInvalidIndex;

        [[nodiscard]] bool IsValid() const noexcept { return Index != kInvalidIndex; }
    };

    class DescriptorHeap final : public Core::NonCopyable
    {
    public:
        bool Initialize(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, u32 capacity, bool shaderVisible);
        void Shutdown();

        [[nodiscard]] DescriptorAllocation Allocate();
        void Free(u32 index);
        void Free(const DescriptorAllocation& allocation);

        [[nodiscard]] DescriptorAllocation GetAt(u32 index) const noexcept;
        [[nodiscard]] ID3D12DescriptorHeap* GetNative() const noexcept { return m_heap.Get(); }
        [[nodiscard]] u32 GetDescriptorSize() const noexcept { return m_descriptorSize; }
        [[nodiscard]] u32 GetCapacity() const noexcept { return m_capacity; }
        [[nodiscard]] u32 GetAllocatedCount() const noexcept { return m_allocatedCount; }

    private:
        ComPtr<ID3D12DescriptorHeap> m_heap;
        D3D12_CPU_DESCRIPTOR_HANDLE m_cpuStart{};
        D3D12_GPU_DESCRIPTOR_HANDLE m_gpuStart{};
        u32 m_descriptorSize = 0;
        u32 m_capacity = 0;
        u32 m_nextIndex = 0;
        u32 m_allocatedCount = 0;
        bool m_shaderVisible = false;
        std::vector<u32> m_freeList;
        mutable std::mutex m_mutex;
    };
} // namespace System::RHI

