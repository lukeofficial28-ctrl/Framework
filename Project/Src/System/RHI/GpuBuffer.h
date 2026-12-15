#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/RHI/GraphicsCommon.h"

#include <cstring>

namespace System::RHI
{
    class GPUBuffer final : public Core::NonCopyable
    {
    public:
        bool CreateUploadBuffer(ID3D12Device* device, u64 sizeInBytes, const void* initialData = nullptr);
        void AdoptResource(ComPtr<ID3D12Resource> resource, u64 sizeInBytes) noexcept;
        void Shutdown();

        [[nodiscard]] ID3D12Resource* GetResource() const noexcept { return m_resource.Get(); }
        [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GetGPUVirtualAddress() const noexcept
        {
            return m_resource ? m_resource->GetGPUVirtualAddress() : 0;
        }
        [[nodiscard]] u64 GetSizeInBytes() const noexcept { return m_sizeInBytes; }
        [[nodiscard]] bool IsValid() const noexcept { return m_resource != nullptr; }

    private:
        ComPtr<ID3D12Resource> m_resource;
        u64 m_sizeInBytes = 0;
    };

    struct ConstantBufferAllocation
    {
        void* CPUPtr = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS GPUAddress = 0;
        u64 SizeInBytes = 0;

        [[nodiscard]] bool IsValid() const noexcept { return CPUPtr != nullptr && GPUAddress != 0; }
    };

    class ConstantBufferRing final : public Core::NonCopyable
    {
    public:
        static constexpr u64 kAlignment = 256;

        ConstantBufferRing() = default;
        ~ConstantBufferRing();

        bool Initialize(ID3D12Device* device, u64 bytesPerFrame, u32 frameCount = kFrameCount);
        void Shutdown();

        void ResetFrame(u32 frameIndex) noexcept;

        [[nodiscard]] ConstantBufferAllocation Allocate(u64 sizeInBytes);

        template <typename T>
        [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS Upload(const T& data)
        {
            const auto alloc = Allocate(sizeof(T));
            if (!alloc.IsValid())
            {
                return 0;
            }
            std::memcpy(alloc.CPUPtr, &data, sizeof(T));
            return alloc.GPUAddress;
        }

        // Uploads an arbitrary contiguous array (e.g. StructuredBuffer<InstanceData>) for Root SRV binding
        [[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS UploadRaw(const void* data, u64 sizeInBytes)
        {
            if (!data || sizeInBytes == 0)
            {
                return 0;
            }
            const auto alloc = Allocate(sizeInBytes);
            if (!alloc.IsValid())
            {
                return 0;
            }
            std::memcpy(alloc.CPUPtr, data, static_cast<std::size_t>(sizeInBytes));
            return alloc.GPUAddress;
        }

    private:
        ComPtr<ID3D12Resource> m_buffer;
        u8* m_mappedBase = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS m_gpuBase = 0;
        u64 m_bytesPerFrame = 0;
        u32 m_frameCount = 0;
        u32 m_currentFrameIndex = 0;
        u64 m_currentOffset = 0;
    };
} // namespace System::RHI

