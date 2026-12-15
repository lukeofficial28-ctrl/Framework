#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/JobSystem.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/Mesh.h"

#include <atomic>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "System/RHI/GraphicsDevice.h"

namespace Engine::Rendering
{
    class MeshLibrary;

    // Multi-core JobSystem parallel CPU glTF / .meshbin preloader paired with batched DX12 GPU uploads.
    // Eliminates startup and scene-transition freezes across all CPU cores (ported from FrameworkDx12).
    class MeshPreloader final : public System::Core::NonCopyable
    {
    public:
        MeshPreloader() = default;
        ~MeshPreloader();

        void Start(const std::filesystem::path& projectRoot, std::vector<std::string> assetPaths);
        void Stop();

        // Uploads up to maxPerFrame decoded meshes to GPU on the main thread in one coalesced texture batch.
        u32 PumpGPUUploads(MeshLibrary& meshLibrary, System::RHI::GraphicsDevice& device, u32 maxPerFrame = 4);

        [[nodiscard]] bool IsRunning() const noexcept;
        [[nodiscard]] bool IsComplete() const noexcept;
        [[nodiscard]] f32 GetProgress() const noexcept;
        [[nodiscard]] u32 GetTotalCount() const noexcept { return m_totalCount.load(std::memory_order_acquire); }
        [[nodiscard]] u32 GetCpuLoadedCount() const noexcept { return m_cpuLoadedCount.load(std::memory_order_acquire); }
        [[nodiscard]] u32 GetUploadedCount() const noexcept { return m_uploadedCount.load(std::memory_order_acquire); }

    private:
        struct ReadyItem
        {
            std::string AssetKey;
            std::unique_ptr<MeshData> Data;
            bool LoadSucceeded = false;
        };

        struct BatchState
        {
            std::mutex Mutex;
            std::deque<ReadyItem> ReadyQueue;
            std::atomic<bool> CancelRequested{ false };
            std::atomic<u32> CpuDoneCount{ 0 };
        };

        std::shared_ptr<BatchState> m_state;
        std::vector<System::Core::JobHandle> m_handles;
        std::atomic<u32> m_totalCount{ 0 };
        std::atomic<u32> m_cpuLoadedCount{ 0 };
        std::atomic<u32> m_uploadedCount{ 0 };
    };
} // namespace Engine::Rendering
