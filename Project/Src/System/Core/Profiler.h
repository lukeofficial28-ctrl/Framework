#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"

#include <array>
#include <mutex>
#include <string>
#include <vector>

namespace System::Core
{
    struct ProfileSample
    {
        std::string Name;
        f64 DurationMs = 0.0;
    };

    class Profiler final : public NonCopyable
    {
    public:
        static constexpr std::size_t kFrameHistorySize = 180;

        static Profiler& Get();

        void BeginFrame();
        void EndFrame(f32 frameTimeMs);
        void RecordScope(const char* name, f64 durationMs);

        [[nodiscard]] const std::array<f32, kFrameHistorySize>& GetFrameTimeHistory() const noexcept
        {
            return m_frameTimeHistory;
        }
        [[nodiscard]] std::size_t GetFrameHistoryOffset() const noexcept
        {
            return m_historyOffset;
        }
        [[nodiscard]] std::vector<ProfileSample> GetLastFrameSamples() const;

    private:
        Profiler() = default;

        mutable std::mutex m_mutex;
        std::array<f32, kFrameHistorySize> m_frameTimeHistory{};
        std::size_t m_historyOffset = 0;
        std::vector<ProfileSample> m_currentFrameSamples;
        std::vector<ProfileSample> m_lastFrameSamples;
    };

#if ENABLE_PROFILER
    class ScopedProfileTimer final : public NonCopyable
    {
    public:
        explicit ScopedProfileTimer(const char* name);
        ~ScopedProfileTimer();

    private:
        const char* m_name = nullptr;
        i64 m_startTick = 0;
    };

#define ENGINE_CONCAT_IMPL(a, b) a##b
#define ENGINE_CONCAT(a, b) ENGINE_CONCAT_IMPL(a, b)
#define ENGINE_PROFILE_SCOPE(name) ::System::Core::ScopedProfileTimer ENGINE_CONCAT(_engineProfileScope_, __LINE__)(name)
#else
#define ENGINE_PROFILE_SCOPE(name) ((void)0)
#endif
} // namespace System::Core

