#include "System/Core/Timer.h"

#include <Windows.h>
#include <algorithm>

namespace System::Core
{
    Timer::Timer()
    {
        LARGE_INTEGER freq{};
        ::QueryPerformanceFrequency(&freq);
        m_frequency = freq.QuadPart;
        Reset();
    }

    void Timer::Reset()
    {
        LARGE_INTEGER now{};
        ::QueryPerformanceCounter(&now);
        m_startCounter = now.QuadPart;
        m_previousCounter = now.QuadPart;
        m_deltaTime = 0.0f;
        m_totalTime = 0.0;
        m_smoothedFPS = 0.0f;
        m_frameCount = 0;
    }

    void Timer::Tick()
    {
        LARGE_INTEGER now{};
        ::QueryPerformanceCounter(&now);

        const i64 elapsedTicks = now.QuadPart - m_previousCounter;
        m_previousCounter = now.QuadPart;

        const f64 dtSec = static_cast<f64>(elapsedTicks) / static_cast<f64>(m_frequency);
        // Clamp delta time to prevent huge physics/animation jumps while debugging
        m_deltaTime = static_cast<f32>(std::clamp(dtSec, 0.0, 0.1));
        m_totalTime = static_cast<f64>(now.QuadPart - m_startCounter) / static_cast<f64>(m_frequency);
        ++m_frameCount;

        if (dtSec > 0.00001)
        {
            const f32 instantFPS = static_cast<f32>(1.0 / dtSec);
            m_smoothedFPS = (m_smoothedFPS <= 0.0f)
                ? instantFPS
                : (m_smoothedFPS * 0.9f + instantFPS * 0.1f);
        }
    }
} // namespace System::Core
