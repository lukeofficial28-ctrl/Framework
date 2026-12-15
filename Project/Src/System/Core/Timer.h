#pragma once

#include "System/Core/CoreTypes.h"

namespace System::Core
{
    class Timer final
    {
    public:
        Timer();

        void Reset();
        void Tick();

        [[nodiscard]] f32 GetDeltaTime() const noexcept { return m_deltaTime; }
        [[nodiscard]] f64 GetTotalTime() const noexcept { return m_totalTime; }
        [[nodiscard]] f32 GetSmoothedFPS() const noexcept { return m_smoothedFPS; }
        [[nodiscard]] u64 GetFrameCount() const noexcept { return m_frameCount; }

    private:
        i64 m_frequency = 0;
        i64 m_startCounter = 0;
        i64 m_previousCounter = 0;
        f32 m_deltaTime = 0.0f;
        f64 m_totalTime = 0.0;
        f32 m_smoothedFPS = 0.0f;
        u64 m_frameCount = 0;
    };
} // namespace System::Core

