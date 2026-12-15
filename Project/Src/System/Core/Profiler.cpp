#include "System/Core/Profiler.h"

#include <Windows.h>

namespace System::Core
{
    namespace
    {
        f64 QueryPerfFrequencyMs()
        {
            static const f64 freqMs = []()
            {
                LARGE_INTEGER freq{};
                ::QueryPerformanceFrequency(&freq);
                return static_cast<f64>(freq.QuadPart) / 1000.0;
            }();
            return freqMs;
        }
    } // namespace

    Profiler& Profiler::Get()
    {
        static Profiler instance;
        return instance;
    }

    void Profiler::BeginFrame()
    {
#if ENABLE_PROFILER
        std::scoped_lock lock(m_mutex);
        m_currentFrameSamples.clear();
#endif
    }

    void Profiler::EndFrame(f32 frameTimeMs)
    {
#if ENABLE_PROFILER
        std::scoped_lock lock(m_mutex);
        m_frameTimeHistory[m_historyOffset] = frameTimeMs;
        m_historyOffset = (m_historyOffset + 1) % kFrameHistorySize;
        m_lastFrameSamples = m_currentFrameSamples;
#else
        (void)frameTimeMs;
#endif
    }

    void Profiler::RecordScope(const char* name, f64 durationMs)
    {
#if ENABLE_PROFILER
        std::scoped_lock lock(m_mutex);
        m_currentFrameSamples.push_back(ProfileSample{ name ? name : "Unnamed", durationMs });
#else
        (void)name;
        (void)durationMs;
#endif
    }

    std::vector<ProfileSample> Profiler::GetLastFrameSamples() const
    {
        std::scoped_lock lock(m_mutex);
        return m_lastFrameSamples;
    }

#if ENABLE_PROFILER
    ScopedProfileTimer::ScopedProfileTimer(const char* name)
        : m_name(name)
    {
        LARGE_INTEGER now{};
        ::QueryPerformanceCounter(&now);
        m_startTick = now.QuadPart;
    }

    ScopedProfileTimer::~ScopedProfileTimer()
    {
        LARGE_INTEGER now{};
        ::QueryPerformanceCounter(&now);
        const f64 durationMs = static_cast<f64>(now.QuadPart - m_startTick) / QueryPerfFrequencyMs();
        Profiler::Get().RecordScope(m_name, durationMs);
    }
#endif
} // namespace System::Core
