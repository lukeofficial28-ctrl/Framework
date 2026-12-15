#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "System/Core/Math.h"
#include "System/RHI/GraphicsDevice.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <array>
#include <functional>
#include <string>

namespace Editor
{
    class ProfilerWindow final
    {
    public:
        void DrawProfiler(
            float smoothedFPS,
            float deltaTimeSec,
            System::RHI::GraphicsDevice& graphicsDevice,
            Engine::Rendering::RenderPipeline& renderPipeline,
            const Engine::Rendering::SceneCamera& sceneCamera,
            const Engine::Scene::World& world);

        void DrawConsole(
            const std::function<void()>& bakeNavCallback = nullptr,
            const std::function<void()>& validateDataCallback = nullptr);

    private:
        // Profiler state
        bool m_pauseCapture = false;
        std::array<float, 120> m_drawCallHistory{};
        std::size_t m_drawCallOffset = 0;

        // JobSystem profiler state
        std::array<float, 120> m_jobUtilHistory{};
        std::size_t m_jobUtilOffset = 0;
        int m_targetWorkerThreads = 0;
        Engine::u64 m_lastCompletedJobs = 0;
        float m_jobsPerSecAccumTime = 0.0f;
        float m_measuredJobsPerSec = 0.0f;
        std::string m_jobBenchmarkResult;

        // Raycast tester state
        System::Math::Vector3 m_rayOrigin{ 0.0f, 4.0f, 0.0f };
        System::Math::Vector3 m_rayDir{ 0.0f, -1.0f, 0.0f };
        float m_rayMaxDist = 40.0f;
        bool m_hasRayDebug = false;
        bool m_lastRayHit = false;
        System::Math::Vector3 m_lastRayStart{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 m_lastRayEnd{ 0.0f, 0.0f, 0.0f };
        std::string m_lastRayMessage = "未実行 (ボタンでレイを照射)";

        // Console state
        int m_logFilterMode = 0; // 0: All, 1: Info+, 2: Warn+, 3: Error only
        bool m_autoScrollLogs = true;
        char m_logSearch[128]{};
        char m_consoleCmd[128]{};
    };
} // namespace Editor

#endif // WITH_EDITOR
