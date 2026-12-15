#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"

#include <Windows.h>
#include <objbase.h>
#include <intrin.h>
#include <algorithm>
#include <chrono>
#include <string>

namespace System::Core
{
    thread_local i32 tl_jobWorkerIndex = -1;

    void JobHandle::Wait() const
    {
        if (!m_counter)
        {
            return;
        }
        while (!m_counter->IsCompleted())
        {
            if (!JobSystem::Instance().ExecuteOneJob(true))
            {
                _mm_pause();
                std::this_thread::yield();
            }
        }
    }

    void JobWorkQueue::Push(std::function<void()> job, JobPriority priority)
    {
        std::size_t p = static_cast<std::size_t>(priority);
        if (p >= static_cast<std::size_t>(JobPriority::Count))
        {
            p = 1;
        }
        std::lock_guard<std::mutex> lk(m_mutex);
        m_jobs[p].push_back(std::move(job));
    }

    bool JobWorkQueue::Pop(std::function<void()>& outJob, i32& outPriority, bool allowLow)
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        const std::size_t maxP = allowLow ? 3u : 2u;
        for (std::size_t p = 0; p < maxP; ++p)
        {
            if (!m_jobs[p].empty())
            {
                outJob = std::move(m_jobs[p].back());
                m_jobs[p].pop_back();
                outPriority = static_cast<i32>(p);
                return true;
            }
        }
        return false;
    }

    bool JobWorkQueue::Steal(std::function<void()>& outJob, i32& outPriority, bool allowLow)
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        const std::size_t maxP = allowLow ? 3u : 2u;
        for (std::size_t p = 0; p < maxP; ++p)
        {
            if (!m_jobs[p].empty())
            {
                outJob = std::move(m_jobs[p].front());
                m_jobs[p].pop_front();
                outPriority = static_cast<i32>(p);
                return true;
            }
        }
        return false;
    }

    std::size_t JobWorkQueue::Size() const
    {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_jobs[0].size() + m_jobs[1].size() + m_jobs[2].size();
    }

    JobSystem& JobSystem::Instance()
    {
        static JobSystem s_instance;
        return s_instance;
    }

    JobSystem::~JobSystem()
    {
        Stop();
    }

    void JobSystem::Start(std::size_t numThreads)
    {
        std::lock_guard<std::mutex> lifeLk(m_lifecycleMutex);
        if (m_running.load(std::memory_order_acquire))
        {
            return;
        }

        const std::size_t hwThreads = std::thread::hardware_concurrency();
        if (numThreads == 0)
        {
            numThreads = (hwThreads > 1) ? (hwThreads - 1) : 1;
            numThreads = std::clamp<std::size_t>(numThreads, 1u, 16u);
        }
        else
        {
            numThreads = std::clamp<std::size_t>(numThreads, 1u, 32u);
        }

        m_maxLowPriorityThreads.store(std::max<std::size_t>(1u, numThreads / 2u), std::memory_order_relaxed);
        for (auto& c : m_queuedJobs) c.store(0, std::memory_order_relaxed);
        for (auto& c : m_activeJobs) c.store(0, std::memory_order_relaxed);
        m_peakActiveWorkers.store(0, std::memory_order_relaxed);

        const auto now = std::chrono::steady_clock::now();
        m_queues.clear();
        m_queues.reserve(numThreads);
        m_telemetry.clear();
        m_telemetry.reserve(numThreads);
        for (std::size_t i = 0; i < numThreads; ++i)
        {
            m_queues.push_back(std::make_unique<JobWorkQueue>());
            auto tel = std::make_unique<WorkerTelemetry>();
            tel->LastSampleTime = now;
            m_telemetry.push_back(std::move(tel));
        }

        m_workerCount.store(numThreads, std::memory_order_release);
        m_running.store(true, std::memory_order_release);

        m_workers.clear();
        m_workers.reserve(numThreads);
        for (std::size_t i = 0; i < numThreads; ++i)
        {
            m_workers.emplace_back(&JobSystem::WorkerLoop, this, static_cast<i32>(i));
            HANDLE hThread = static_cast<HANDLE>(m_workers.back().native_handle());
            ::SetThreadPriority(hThread, THREAD_PRIORITY_ABOVE_NORMAL);
            const std::wstring name = L"JobWorker_" + std::to_wstring(i);
            ::SetThreadDescription(hThread, name.c_str());
        }

        ENGINE_LOG_INFO("JobSystem", "Started work-stealing JobSystem with " + std::to_string(numThreads) + " worker threads.");
    }

    void JobSystem::Stop()
    {
        std::vector<std::thread> workersToJoin;
        {
            std::lock_guard<std::mutex> lifeLk(m_lifecycleMutex);
            if (!m_running.load(std::memory_order_acquire))
            {
                return;
            }
            {
                std::lock_guard<std::mutex> wakeLk(m_wakeMutex);
                m_running.store(false, std::memory_order_release);
            }
            m_wakeCv.notify_all();
            workersToJoin = std::move(m_workers);
            m_workers.clear();
        }

        for (auto& worker : workersToJoin)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }

        {
            std::lock_guard<std::mutex> lifeLk(m_lifecycleMutex);
            m_queues.clear();
            m_telemetry.clear();
            m_workerCount.store(0, std::memory_order_release);
            for (auto& c : m_queuedJobs) c.store(0, std::memory_order_relaxed);
            for (auto& c : m_activeJobs) c.store(0, std::memory_order_relaxed);
        }
    }

    void JobSystem::Restart(std::size_t numThreads)
    {
        Stop();
        Start(numThreads);
    }

    void JobSystem::ResetTelemetryStats()
    {
        m_peakActiveWorkers.store(0, std::memory_order_relaxed);
        m_totalCompletedJobs.store(0, std::memory_order_relaxed);
        m_totalStolenJobs.store(0, std::memory_order_relaxed);

        std::lock_guard<std::mutex> lifeLk(m_lifecycleMutex);
        const auto now = std::chrono::steady_clock::now();
        for (auto& tel : m_telemetry)
        {
            if (!tel) continue;
            tel->CompletedJobs.store(0, std::memory_order_relaxed);
            tel->StolenJobs.store(0, std::memory_order_relaxed);
            tel->TotalBusyUs.store(0, std::memory_order_relaxed);
            tel->SmoothedUsage.store(0.0f, std::memory_order_relaxed);
            tel->LastSampleBusyUs = 0;
            tel->LastSampleTime = now;
        }
    }

    std::vector<WorkerStatsSnapshot> JobSystem::SampleWorkerSnapshots()
    {
        std::vector<WorkerStatsSnapshot> out;
        std::lock_guard<std::mutex> lifeLk(m_lifecycleMutex);
        const auto now = std::chrono::steady_clock::now();
        out.reserve(m_telemetry.size());

        for (std::size_t i = 0; i < m_telemetry.size(); ++i)
        {
            auto& tel = *m_telemetry[i];
            const u64 busyUs = tel.TotalBusyUs.load(std::memory_order_relaxed);
            const auto dtUs = std::chrono::duration_cast<std::chrono::microseconds>(now - tel.LastSampleTime).count();

            f32 smoothed = tel.SmoothedUsage.load(std::memory_order_relaxed);
            if (dtUs >= 35000) // Sample ~28Hz for crisp, responsive bars without flicker
            {
                const u64 deltaBusy = (busyUs >= tel.LastSampleBusyUs) ? (busyUs - tel.LastSampleBusyUs) : 0u;
                f32 instant = std::clamp(static_cast<f32>(deltaBusy) / static_cast<f32>(dtUs), 0.0f, 1.0f);
                if (tel.IsActive.load(std::memory_order_relaxed) && instant < 0.85f)
                {
                    // Job is currently mid-execution inside this window (busyUs updates on finish), so show live activity immediately!
                    instant = 1.0f;
                }
                smoothed = smoothed * 0.55f + instant * 0.45f;
                if (smoothed < 0.005f) smoothed = 0.0f;
                tel.SmoothedUsage.store(smoothed, std::memory_order_relaxed);
                tel.LastSampleBusyUs = busyUs;
                tel.LastSampleTime = now;
            }
            else if (tel.IsActive.load(std::memory_order_relaxed) && smoothed < 0.60f)
            {
                smoothed = 0.80f;
            }

            WorkerStatsSnapshot snap{};
            snap.WorkerId = static_cast<i32>(i);
            snap.IsActive = tel.IsActive.load(std::memory_order_relaxed);
            snap.ActivePriority = tel.ActivePriority.load(std::memory_order_relaxed);
            snap.UsageRatio = smoothed;
            snap.CompletedJobs = tel.CompletedJobs.load(std::memory_order_relaxed);
            snap.StolenJobs = tel.StolenJobs.load(std::memory_order_relaxed);
            snap.QueuedLocal = (i < m_queues.size()) ? static_cast<u32>(m_queues[i]->Size()) : 0u;
            out.push_back(snap);
        }
        return out;
    }

    JobHandle JobSystem::Execute(std::function<void()> job, JobPriority priority)
    {
        auto counter = std::make_shared<JobCounter>(1);
        PushJob([fn = std::move(job), counter]()
        {
            if (fn)
            {
                fn();
            }
            counter->Decrement();
        }, priority);
        return JobHandle(std::move(counter));
    }

    void JobSystem::PushJob(std::function<void()> job, JobPriority priority)
    {
        if (!job)
        {
            return;
        }
        if (!m_running.load(std::memory_order_acquire) || m_queues.empty())
        {
            Start();
        }
        if (m_queues.empty())
        {
            job();
            return;
        }

        std::size_t pIdx = static_cast<std::size_t>(priority);
        if (pIdx >= 3u) pIdx = 1u;

        m_queuedJobs[pIdx].fetch_add(1, std::memory_order_relaxed);
        std::size_t targetQueue = 0;
        if (tl_jobWorkerIndex >= 0 && static_cast<std::size_t>(tl_jobWorkerIndex) < m_queues.size())
        {
            targetQueue = static_cast<std::size_t>(tl_jobWorkerIndex);
        }
        else
        {
            targetQueue = m_roundRobinIndex.fetch_add(1, std::memory_order_relaxed) % m_queues.size();
        }

        m_queues[targetQueue]->Push(std::move(job), priority);
        m_wakeCv.notify_one();
    }

    void JobSystem::RunFetchedJob(const std::function<void()>& job, i32 priority, bool wasStolen)
    {
        const std::size_t pIdx = (priority >= 0 && priority < 3) ? static_cast<std::size_t>(priority) : 1u;
        const std::size_t prevQueued = m_queuedJobs[pIdx].load(std::memory_order_relaxed);
        if (prevQueued > 0)
        {
            m_queuedJobs[pIdx].fetch_sub(1, std::memory_order_relaxed);
        }

        m_activeJobs[pIdx].fetch_add(1, std::memory_order_relaxed);

        // Update peak concurrent active workers atomically
        const std::size_t totalActive = GetTotalActiveJobCount();
        std::size_t prevPeak = m_peakActiveWorkers.load(std::memory_order_relaxed);
        while (totalActive > prevPeak &&
               !m_peakActiveWorkers.compare_exchange_weak(prevPeak, totalActive, std::memory_order_relaxed))
        {
        }

        WorkerTelemetry* tel = nullptr;
        if (tl_jobWorkerIndex >= 0 && static_cast<std::size_t>(tl_jobWorkerIndex) < m_telemetry.size())
        {
            tel = m_telemetry[static_cast<std::size_t>(tl_jobWorkerIndex)].get();
            tel->IsActive.store(true, std::memory_order_relaxed);
            tel->ActivePriority.store(static_cast<i32>(pIdx), std::memory_order_relaxed);
        }

        const auto t0 = std::chrono::steady_clock::now();
        try
        {
            job();
        }
        catch (const std::exception& e)
        {
            ENGINE_LOG_ERROR("JobSystem", std::string("Job exception: ") + e.what());
        }
        catch (...)
        {
            ENGINE_LOG_ERROR("JobSystem", "Unknown job exception.");
        }
        const auto t1 = std::chrono::steady_clock::now();
        const u64 durUs = static_cast<u64>(std::max<i64>(1, std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()));

        if (tel)
        {
            tel->TotalBusyUs.fetch_add(durUs, std::memory_order_relaxed);
            tel->CompletedJobs.fetch_add(1, std::memory_order_relaxed);
            if (wasStolen)
            {
                tel->StolenJobs.fetch_add(1, std::memory_order_relaxed);
            }
            tel->ActivePriority.store(-1, std::memory_order_relaxed);
            tel->IsActive.store(false, std::memory_order_relaxed);
        }

        m_totalCompletedJobs.fetch_add(1, std::memory_order_relaxed);
        if (wasStolen)
        {
            m_totalStolenJobs.fetch_add(1, std::memory_order_relaxed);
        }
        m_activeJobs[pIdx].fetch_sub(1, std::memory_order_release);
    }

    bool JobSystem::ExecuteOneJob(bool allowLow)
    {
        if (m_queues.empty())
        {
            return false;
        }

        std::function<void()> job;
        i32 priority = 0;
        const bool canRunLow = allowLow && (m_activeJobs[2].load(std::memory_order_relaxed) < m_maxLowPriorityThreads.load(std::memory_order_relaxed));

        if (tl_jobWorkerIndex >= 0 && static_cast<std::size_t>(tl_jobWorkerIndex) < m_queues.size())
        {
            if (m_queues[static_cast<std::size_t>(tl_jobWorkerIndex)]->Pop(job, priority, canRunLow))
            {
                RunFetchedJob(job, priority, false);
                return true;
            }
        }

        const std::size_t queueCount = m_queues.size();
        const std::size_t startOffset = (tl_jobWorkerIndex >= 0) ? static_cast<std::size_t>(tl_jobWorkerIndex + 1) : 0u;
        for (std::size_t i = 0; i < queueCount; ++i)
        {
            const std::size_t idx = (startOffset + i) % queueCount;
            if (static_cast<i32>(idx) == tl_jobWorkerIndex)
            {
                continue;
            }
            if (m_queues[idx]->Steal(job, priority, canRunLow))
            {
                RunFetchedJob(job, priority, true);
                return true;
            }
        }
        return false;
    }

    void JobSystem::ParallelFor(
        std::size_t count,
        const std::function<void(std::size_t)>& body,
        std::size_t minBatchSize,
        JobPriority priority)
    {
        if (count == 0 || !body)
        {
            return;
        }
        if (!m_running.load(std::memory_order_acquire))
        {
            Start();
        }
        const std::size_t workers = std::max<std::size_t>(1u, GetWorkerCount());
        const std::size_t batchSize = std::max<std::size_t>(minBatchSize, (count + workers - 1u) / workers);
        const std::size_t numBatches = (count + batchSize - 1u) / batchSize;
        if (numBatches <= 1)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                body(i);
            }
            return;
        }

        auto counter = std::make_shared<JobCounter>(static_cast<i32>(numBatches));
        for (std::size_t b = 0; b < numBatches; ++b)
        {
            const std::size_t begin = b * batchSize;
            const std::size_t end = std::min(count, begin + batchSize);
            PushJob([&body, begin, end, counter]()
            {
                for (std::size_t i = begin; i < end; ++i)
                {
                    body(i);
                }
                counter->Decrement();
            }, priority);
        }
        JobHandle(counter).Wait();
    }

    void JobSystem::WorkerLoop(i32 workerId)
    {
        tl_jobWorkerIndex = workerId;
        // Initialize MTA COM so WIC/DirectXTex texture decoding is thread-safe on every worker
        const HRESULT comHr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);

        while (m_running.load(std::memory_order_acquire))
        {
            if (ExecuteOneJob(true))
            {
                continue;
            }

            std::unique_lock<std::mutex> lk(m_wakeMutex);
            m_wakeCv.wait_for(lk, std::chrono::milliseconds(2), [this]()
            {
                return !m_running.load(std::memory_order_acquire) || GetPendingJobCount() > 0;
            });
        }

        if (SUCCEEDED(comHr))
        {
            ::CoUninitialize();
        }
        tl_jobWorkerIndex = -1;
    }
} // namespace System::Core
