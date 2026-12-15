#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace System::Core
{
    // Thread-local worker index (-1 for main/external threads)
    extern thread_local i32 tl_jobWorkerIndex;

    enum class JobPriority : u8
    {
        High = 0,   // Immediate gameplay / preload tasks
        Normal = 1, // General parallel compute tasks
        Low = 2,    // Background streaming tasks
        Count = 3
    };

    struct WorkerStatsSnapshot
    {
        i32 WorkerId = 0;
        bool IsActive = false;
        i32 ActivePriority = -1; // -1: Idle, 0: High, 1: Normal, 2: Low
        f32 UsageRatio = 0.0f;   // 0.0 .. 1.0 smoothed busy fraction
        u64 CompletedJobs = 0;
        u64 StolenJobs = 0;
        u32 QueuedLocal = 0;
    };

    class JobCounter final
    {
    public:
        explicit JobCounter(i32 initialCount = 1) noexcept : m_count(initialCount) {}

        void Increment() noexcept { m_count.fetch_add(1, std::memory_order_relaxed); }
        void Decrement() noexcept { m_count.fetch_sub(1, std::memory_order_release); }
        [[nodiscard]] bool IsCompleted() const noexcept { return m_count.load(std::memory_order_acquire) <= 0; }

    private:
        std::atomic<i32> m_count;
    };

    class JobHandle final
    {
    public:
        JobHandle() = default;
        explicit JobHandle(std::shared_ptr<JobCounter> counter) noexcept : m_counter(std::move(counter)) {}

        [[nodiscard]] bool IsCompleted() const noexcept { return !m_counter || m_counter->IsCompleted(); }
        [[nodiscard]] bool IsValid() const noexcept { return m_counter != nullptr; }

        // Helping-Wait: executes queued jobs while waiting so caller thread never stalls uselessly
        void Wait() const;

    private:
        std::shared_ptr<JobCounter> m_counter;
    };

    // Cache-line aligned per-worker priority deque
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324)
#endif
    class alignas(64) JobWorkQueue final
    {
    public:
        void Push(std::function<void()> job, JobPriority priority = JobPriority::Normal);
        bool Pop(std::function<void()>& outJob, i32& outPriority, bool allowLow);
        bool Steal(std::function<void()>& outJob, i32& outPriority, bool allowLow);
        [[nodiscard]] std::size_t Size() const;

    private:
        std::deque<std::function<void()>> m_jobs[3];
        mutable std::mutex m_mutex;
    };

    struct alignas(64) WorkerTelemetry
    {
        std::atomic<bool> IsActive{ false };
        std::atomic<i32> ActivePriority{ -1 };
        std::atomic<u64> CompletedJobs{ 0 };
        std::atomic<u64> StolenJobs{ 0 };
        std::atomic<u64> TotalBusyUs{ 0 };
        std::atomic<f32> SmoothedUsage{ 0.0f };

        // Updated periodically on snapshot / sampling
        u64 LastSampleBusyUs = 0;
        std::chrono::steady_clock::time_point LastSampleTime{};
    };
#ifdef _MSC_VER
#pragma warning(pop)
#endif

    // High-throughput Work-Stealing Multi-Threaded JobSystem with per-worker telemetry
    class JobSystem final : public NonCopyable
    {
    public:
        static JobSystem& Instance();

        // Starts worker threads (0 = hardware_concurrency() - 1, clamped 1..16)
        void Start(std::size_t numThreads = 0);
        void Stop();
        void Restart(std::size_t numThreads);

        JobHandle Execute(std::function<void()> job, JobPriority priority = JobPriority::Normal);
        void PushJob(std::function<void()> job, JobPriority priority = JobPriority::Normal);

        // Executes 1 job from own or stolen queue (used by workers & Helping-Wait)
        bool ExecuteOneJob(bool allowLow = true);

        // Parallel loop over [0, count) split into balanced chunks
        void ParallelFor(
            std::size_t count,
            const std::function<void(std::size_t)>& body,
            std::size_t minBatchSize = 1,
            JobPriority priority = JobPriority::Normal);

        [[nodiscard]] std::size_t GetWorkerCount() const noexcept { return m_workerCount.load(std::memory_order_acquire); }
        [[nodiscard]] bool IsRunning() const noexcept { return m_running.load(std::memory_order_acquire); }
        [[nodiscard]] std::size_t GetPendingJobCount() const noexcept
        {
            return m_queuedJobs[0].load(std::memory_order_relaxed) +
                   m_queuedJobs[1].load(std::memory_order_relaxed) +
                   m_queuedJobs[2].load(std::memory_order_relaxed);
        }
        void GetQueueStatus(u32& outHigh, u32& outNormal, u32& outLow) const noexcept
        {
            outHigh   = static_cast<u32>(m_queuedJobs[0].load(std::memory_order_relaxed));
            outNormal = static_cast<u32>(m_queuedJobs[1].load(std::memory_order_relaxed));
            outLow    = static_cast<u32>(m_queuedJobs[2].load(std::memory_order_relaxed));
        }
        [[nodiscard]] std::size_t GetActiveJobCount(JobPriority priority) const noexcept
        {
            const std::size_t idx = static_cast<std::size_t>(priority);
            return (idx < 3u) ? m_activeJobs[idx].load(std::memory_order_relaxed) : 0u;
        }
        [[nodiscard]] std::size_t GetTotalActiveJobCount() const noexcept
        {
            return m_activeJobs[0].load(std::memory_order_relaxed) +
                   m_activeJobs[1].load(std::memory_order_relaxed) +
                   m_activeJobs[2].load(std::memory_order_relaxed);
        }
        [[nodiscard]] std::size_t GetPeakActiveWorkerCount() const noexcept
        {
            return m_peakActiveWorkers.load(std::memory_order_relaxed);
        }
        [[nodiscard]] u64 GetTotalJobsCompleted() const noexcept
        {
            return m_totalCompletedJobs.load(std::memory_order_relaxed);
        }
        [[nodiscard]] u64 GetTotalJobsStolen() const noexcept
        {
            return m_totalStolenJobs.load(std::memory_order_relaxed);
        }
        [[nodiscard]] std::size_t GetMaxLowPriorityThreads() const noexcept
        {
            return m_maxLowPriorityThreads.load(std::memory_order_relaxed);
        }

        void ResetTelemetryStats();
        [[nodiscard]] std::vector<WorkerStatsSnapshot> SampleWorkerSnapshots();

    private:
        JobSystem() = default;
        ~JobSystem();

        void WorkerLoop(i32 workerId);
        void RunFetchedJob(const std::function<void()>& job, i32 priority, bool wasStolen);

        mutable std::mutex m_lifecycleMutex;
        std::vector<std::thread> m_workers;
        std::vector<std::unique_ptr<JobWorkQueue>> m_queues;
        std::vector<std::unique_ptr<WorkerTelemetry>> m_telemetry;

        std::atomic<bool> m_running{ false };
        std::atomic<std::size_t> m_workerCount{ 0 };
        std::atomic<std::size_t> m_roundRobinIndex{ 0 };
        std::atomic<std::size_t> m_queuedJobs[3]{};
        std::atomic<std::size_t> m_activeJobs[3]{};
        std::atomic<std::size_t> m_peakActiveWorkers{ 0 };
        std::atomic<u64> m_totalCompletedJobs{ 0 };
        std::atomic<u64> m_totalStolenJobs{ 0 };
        std::atomic<std::size_t> m_maxLowPriorityThreads{ 1 };

        std::mutex m_wakeMutex;
        std::condition_variable m_wakeCv;
    };
} // namespace System::Core

