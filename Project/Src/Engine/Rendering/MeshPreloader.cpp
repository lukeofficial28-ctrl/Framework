#include "Engine/Rendering/MeshPreloader.h"
#include "System/Core/Logger.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/ModelLoader.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <unordered_set>

namespace Engine::Rendering
{
    namespace
    {
        std::string NormalizeSlashes(const std::string& raw)
        {
            std::string out = raw;
            for (char& c : out)
            {
                if (c == '\\')
                {
                    c = '/';
                }
            }
            return out;
        }

        std::string ToLowerAscii(const std::string& s)
        {
            std::string out = s;
            for (char& c : out)
            {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            return out;
        }
    } // namespace

    MeshPreloader::~MeshPreloader()
    {
        Stop();
    }

    void MeshPreloader::Start(const std::filesystem::path& projectRoot, std::vector<std::string> assetPaths)
    {
        Stop();

        // Canonicalize relative to projectRoot & deduplicate (eliminates relative vs absolute duplicates)
        std::unordered_set<std::string> seenLower;
        std::vector<std::string> uniquePaths;
        uniquePaths.reserve(assetPaths.size());
        for (const auto& raw : assetPaths)
        {
            if (raw.empty() || raw.rfind("Primitive:", 0) == 0)
            {
                continue;
            }
            std::filesystem::path p(raw);
            if (p.is_absolute() && !projectRoot.empty())
            {
                std::error_code ec;
                const auto rel = std::filesystem::relative(p, projectRoot, ec);
                if (!ec && !rel.empty())
                {
                    p = rel;
                }
            }
            const std::string normalized = NormalizeSlashes(p.lexically_normal().generic_string());
            if (seenLower.insert(ToLowerAscii(normalized)).second)
            {
                uniquePaths.push_back(normalized);
            }
        }

        m_totalCount.store(static_cast<u32>(uniquePaths.size()), std::memory_order_release);
        m_cpuLoadedCount.store(0, std::memory_order_release);
        m_uploadedCount.store(0, std::memory_order_release);

        if (uniquePaths.empty())
        {
            return;
        }

        auto state = std::make_shared<BatchState>();
        m_state = state;
        m_handles.clear();
        m_handles.reserve(uniquePaths.size());

        auto& jobs = System::Core::JobSystem::Instance();
        if (!jobs.IsRunning())
        {
            jobs.Start();
        }

        ENGINE_LOG_INFO(
            "MeshPreloader",
            "Dispatching " + std::to_string(uniquePaths.size()) +
            " Stage meshes in parallel across " + std::to_string(jobs.GetWorkerCount()) + " JobSystem workers.");

        for (const auto& assetKey : uniquePaths)
        {
            m_handles.push_back(jobs.Execute([this, state, projectRoot, assetKey]()
            {
                ReadyItem item{};
                item.AssetKey = assetKey;

                if (!state->CancelRequested.load(std::memory_order_acquire))
                {
                    std::filesystem::path fullPath(assetKey);
                    if (fullPath.is_relative())
                    {
                        fullPath = projectRoot / fullPath;
                    }

                    item.Data = std::make_unique<MeshData>();
                    if (std::filesystem::exists(fullPath))
                    {
                        item.LoadSucceeded = GLTFLoader::LoadFromFile(fullPath, *item.Data);
                    }
                }

                state->CpuDoneCount.fetch_add(1, std::memory_order_release);
                m_cpuLoadedCount.store(state->CpuDoneCount.load(std::memory_order_acquire), std::memory_order_release);

                if (!state->CancelRequested.load(std::memory_order_acquire))
                {
                    std::lock_guard<std::mutex> lock(state->Mutex);
                    state->ReadyQueue.push_back(std::move(item));
                }
            }, System::Core::JobPriority::High));
        }
    }

    void MeshPreloader::Stop()
    {
        if (m_state)
        {
            m_state->CancelRequested.store(true, std::memory_order_release);
        }
        for (const auto& handle : m_handles)
        {
            handle.Wait();
        }
        m_handles.clear();
        if (m_state)
        {
            std::lock_guard<std::mutex> lock(m_state->Mutex);
            m_state->ReadyQueue.clear();
        }
        m_state.reset();
    }

    u32 MeshPreloader::PumpGPUUploads(MeshLibrary& meshLibrary, System::RHI::GraphicsDevice& device, u32 maxPerFrame)
    {
        if (!m_state || maxPerFrame == 0)
        {
            return 0;
        }

        std::vector<ReadyItem> batch;
        batch.reserve(maxPerFrame);
        {
            std::lock_guard<std::mutex> lock(m_state->Mutex);
            while (batch.size() < maxPerFrame && !m_state->ReadyQueue.empty())
            {
                batch.push_back(std::move(m_state->ReadyQueue.front()));
                m_state->ReadyQueue.pop_front();
            }
        }

        if (batch.empty())
        {
            return 0;
        }

        // Single coalesced DX12 command list + single WaitForGPU for the entire batch!
        device.BeginTextureUploadBatch();
        u32 uploaded = 0;
        for (auto& item : batch)
        {
            if (item.LoadSucceeded && item.Data && !meshLibrary.IsLoaded(item.AssetKey))
            {
                meshLibrary.RegisterLoadedMesh(item.AssetKey, *item.Data);
            }
            m_uploadedCount.fetch_add(1, std::memory_order_release);
            ++uploaded;
        }
        device.EndTextureUploadBatch();

        return uploaded;
    }

    bool MeshPreloader::IsRunning() const noexcept
    {
        const u32 total = m_totalCount.load(std::memory_order_acquire);
        if (total == 0)
        {
            return false;
        }
        return m_uploadedCount.load(std::memory_order_acquire) < total;
    }

    bool MeshPreloader::IsComplete() const noexcept
    {
        return !IsRunning();
    }

    f32 MeshPreloader::GetProgress() const noexcept
    {
        const u32 total = m_totalCount.load(std::memory_order_acquire);
        if (total == 0)
        {
            return 1.0f;
        }
        const f32 cpuFrac = static_cast<f32>(m_cpuLoadedCount.load(std::memory_order_acquire)) / static_cast<f32>(total);
        const f32 gpuFrac = static_cast<f32>(m_uploadedCount.load(std::memory_order_acquire)) / static_cast<f32>(total);
        return std::clamp(cpuFrac * 0.70f + gpuFrac * 0.30f, 0.0f, 1.0f);
    }
} // namespace Engine::Rendering
