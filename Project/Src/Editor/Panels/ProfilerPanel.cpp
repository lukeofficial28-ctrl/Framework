#include "Editor/Panels/ProfilerPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "Engine/AI/NavigationSystem.h"
#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"
#include "System/Core/Profiler.h"

#include <DirectXMath.h>
#include <Windows.h>
#include <Psapi.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace Editor
{
    namespace
    {
        std::string ToLowerCopy(std::string s)
        {
            for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        }

        bool RaycastWorldMeshes(
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary,
            const System::Math::Vector3& origin,
            const System::Math::Vector3& dir,
            float maxDist,
            System::Math::Vector3& outHitPos,
            float& outHitDist,
            std::string& outHitEntityName)
        {
            const float dLen = std::sqrt(dir.X * dir.X + dir.Y * dir.Y + dir.Z * dir.Z);
            if (dLen < 1e-5f) return false;
            const System::Math::Vector3 nd{ dir.X / dLen, dir.Y / dLen, dir.Z / dLen };
            const System::Math::Vector3 worldEnd{
                origin.X + nd.X * maxDist,
                origin.Y + nd.Y * maxDist,
                origin.Z + nd.Z * maxDist
            };

            float bestFrac = 1.0f;
            bool hitAny = false;
            std::string hitName;

            const DirectX::XMVECTOR oVec = DirectX::XMVectorSet(origin.X, origin.Y, origin.Z, 1.0f);
            const DirectX::XMVECTOR eVec = DirectX::XMVectorSet(worldEnd.X, worldEnd.Y, worldEnd.Z, 1.0f);

            for (const auto& ent : world.GetEntities())
            {
                if (!ent.Active || !ent.MeshRenderer.Enabled || ent.MeshRenderer.MeshAssetPath.empty())
                {
                    continue;
                }
                const auto* mesh = meshLibrary.GetOrLoad(ent.MeshRenderer.MeshAssetPath);
                if (!mesh || !mesh->HasCollisionGeometry()) continue;

                DirectX::XMVECTOR det{};
                const DirectX::XMMATRIX invWorld = DirectX::XMMatrixInverse(&det, ent.Transform.WorldMatrix.ToXMMatrix());
                if (std::abs(DirectX::XMVectorGetX(det)) < 1e-8f) continue;

                const auto localO = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(oVec, invWorld));
                const auto localE = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(eVec, invWorld));

                float frac = 1.0f;
                if (mesh->RaycastSegmentLocal(localO, localE, frac, 0.001f) && frac < bestFrac)
                {
                    bestFrac = frac;
                    hitAny = true;
                    hitName = ent.Name;
                }
            }

            if (hitAny)
            {
                outHitDist = maxDist * bestFrac;
                outHitPos = {
                    origin.X + nd.X * outHitDist,
                    origin.Y + nd.Y * outHitDist,
                    origin.Z + nd.Z * outHitDist
                };
                outHitEntityName = hitName;
            }
            return hitAny;
        }
    } // namespace

    void ProfilerWindow::DrawProfiler(
        float smoothedFPS,
        float deltaTimeSec,
        System::RHI::GraphicsDevice& graphicsDevice,
        Engine::Rendering::RenderPipeline& renderPipeline,
        const Engine::Rendering::SceneCamera& sceneCamera,
        const Engine::Scene::World& world)
    {
        const auto& renderStats = renderPipeline.GetLastFrameStats();
        if (!m_pauseCapture)
        {
            m_drawCallHistory[m_drawCallOffset] = static_cast<float>(renderStats.DrawCalls);
            m_drawCallOffset = (m_drawCallOffset + 1u) % m_drawCallHistory.size();
        }

        if (m_hasRayDebug)
        {
            auto& dbg = renderPipeline.GetDebugPass();
            dbg.DrawLine(
                m_lastRayStart,
                m_lastRayEnd,
                m_lastRayHit ? System::Math::Vector4{ 1.0f, 0.20f, 0.18f, 1.0f } : System::Math::Vector4{ 0.30f, 1.0f, 0.35f, 1.0f },
                false);
            if (m_lastRayHit)
            {
                dbg.DrawSphere(m_lastRayEnd, 0.16f, { 1.0f, 0.90f, 0.15f, 1.0f }, 10, false);
            }
        }

        if (!ImGui::Begin(WinId::Profiler))
        {
            ImGui::End();
            return;
        }

        if (ImGui::BeginTabBar("##ProfilerSubTabs"))
        {
            //=================================================================
            // SUB-TAB 1: System & Metrics (FPS / CPU Scopes / DXGI 1.4 VRAM)
            //=================================================================
            if (ImGui::BeginTabItem("システム & メトリクス"))
            {
                const ImVec4 fpsColor = (smoothedFPS >= 58.0f)
                    ? ImVec4(0.28f, 0.94f, 0.48f, 1.0f)
                    : (smoothedFPS >= 30.0f ? ImVec4(0.96f, 0.80f, 0.25f, 1.0f) : ImVec4(0.96f, 0.32f, 0.30f, 1.0f));
                ImGui::TextColored(
                    fpsColor,
                    "FPS: %.1f  |  フレーム: %.2f ms  |  構成: %s  |  GPU: %s",
                    smoothedFPS,
                    deltaTimeSec * 1000.0f,
                    System::Core::GetBuildConfigurationName(),
                    graphicsDevice.GetAdapterName().c_str());
                ImGui::SameLine(0.0f, 16.0f);
                ImGui::Checkbox("計測一時停止", &m_pauseCapture);
                ImGui::SameLine();
                bool vsync = graphicsDevice.IsVSyncEnabled();
                if (ImGui::Checkbox("VSync", &vsync))
                {
                    graphicsDevice.SetVSyncEnabled(vsync);
                }
                ImGui::SameLine();
                ImGui::TextColored(
                    graphicsDevice.IsTearingSupported() ? ImVec4(0.40f, 0.95f, 0.50f, 1.0f) : ImVec4(0.65f, 0.65f, 0.70f, 1.0f),
                    graphicsDevice.IsTearingSupported() ? "(VRR対応)" : "(VRR非対応)");

                ImGui::Separator();

                const bool twoCol = ImGui::GetContentRegionAvail().x > 520.0f;
                if (twoCol) ImGui::Columns(2, "##ProfCols", false);

                // Left: Frame graph + CPU scopes
                const auto& profiler = System::Core::Profiler::Get();
                const auto& history = profiler.GetFrameTimeHistory();
                char frameOverlay[64]{};
                std::snprintf(frameOverlay, sizeof(frameOverlay), "%.2f ms (60FPS = 16.67ms)", deltaTimeSec * 1000.0f);
                ImGui::PlotLines(
                    "##CpuFrameGraph",
                    history.data(),
                    static_cast<int>(history.size()),
                    static_cast<int>(profiler.GetFrameHistoryOffset()),
                    frameOverlay,
                    0.0f,
                    33.3f,
                    ImVec2(-1.0f, 64.0f));

                const auto samples = profiler.GetLastFrameSamples();
                if (ImGui::BeginTable("##CpuScopeTbl", 3, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
                {
                    ImGui::TableSetupColumn("CPU計測スコープ", ImGuiTableColumnFlags_WidthStretch, 0.45f);
                    ImGui::TableSetupColumn("時間 (ms)", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                    ImGui::TableSetupColumn("負荷バー", ImGuiTableColumnFlags_WidthStretch, 0.38f);
                    ImGui::TableHeadersRow();

                    const float denom = std::max(0.1f, deltaTimeSec * 1000.0f);
                    for (const auto& s : samples)
                    {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(s.Name.c_str());
                        ImGui::TableNextColumn();
                        ImGui::Text("%.3f", s.DurationMs);
                        ImGui::TableNextColumn();
                        const float ratio = std::clamp(static_cast<float>(s.DurationMs) / denom, 0.0f, 1.0f);
                        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.30f, 0.72f, 0.96f, 1.0f));
                        ImGui::ProgressBar(ratio, ImVec2(-1.0f, 12.0f), "");
                        ImGui::PopStyleColor();
                    }
                    ImGui::EndTable();
                }

                if (twoCol) ImGui::NextColumn();

                // Right: Real DXGI 1.4 VRAM + Process RAM
                Engine::u64 vramUsage = 0;
                Engine::u64 vramBudget = 0;
                if (graphicsDevice.QueryLocalVramInfo(vramUsage, vramBudget) && vramBudget > 0)
                {
                    const float vramFrac = std::clamp(static_cast<float>(vramUsage) / static_cast<float>(vramBudget), 0.0f, 1.0f);
                    const double usageMb = static_cast<double>(vramUsage) / (1024.0 * 1024.0);
                    const double budgetMb = static_cast<double>(vramBudget) / (1024.0 * 1024.0);
                    char vramLabel[96]{};
                    std::snprintf(vramLabel, sizeof(vramLabel), "VRAM: %.0f MB / %.0f MB (%.1f%%)", usageMb, budgetMb, vramFrac * 100.0f);
                    const ImVec4 vramCol = (vramFrac < 0.75f)
                        ? ImVec4(0.22f, 0.75f, 0.92f, 1.0f)
                        : (vramFrac < 0.90f ? ImVec4(0.95f, 0.75f, 0.22f, 1.0f) : ImVec4(0.95f, 0.28f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, vramCol);
                    ImGui::ProgressBar(vramFrac, ImVec2(-1.0f, 18.0f), vramLabel);
                    ImGui::PopStyleColor();
                }

                PROCESS_MEMORY_COUNTERS_EX memCounters{};
                if (::GetProcessMemoryInfo(
                        ::GetCurrentProcess(),
                        reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memCounters),
                        sizeof(memCounters)))
                {
                    const double wsMb = static_cast<double>(memCounters.WorkingSetSize) / (1024.0 * 1024.0);
                    const double privMb = static_cast<double>(memCounters.PrivateUsage) / (1024.0 * 1024.0);
                    ImGui::Text("プロセスRAM: WorkingSet %.1f MB  |  Private %.1f MB", wsMb, privMb);
                }

                ImGui::Text("シーンエンティティ数: %zu  |  アクティブVFX粒数: %u",
                    world.GetEntities().size(),
                    renderPipeline.GetParticlePass().GetActiveParticleCount());

                auto& nav = Engine::AI::NavigationSystem::Instance();
                ImGui::Text("NavMesh: %s (%d ポリゴン)",
                    nav.HasNavMesh() ? "構築済み" : "未構築",
                    nav.GetPolygonCount());

                if (twoCol) ImGui::Columns(1);
                ImGui::EndTabItem();
            }

            //=================================================================
            // SUB-TAB 2: JobSystem Multi-Threading Monitor (Pro Thread Profiler)
            //=================================================================
            if (ImGui::BeginTabItem("JobSystem (マルチスレッド)"))
            {
                auto& js = System::Core::JobSystem::Instance();
                const std::size_t workers = js.GetWorkerCount();
                Engine::u32 qHigh = 0, qNorm = 0, qLow = 0;
                js.GetQueueStatus(qHigh, qNorm, qLow);
                const std::size_t aHigh = js.GetActiveJobCount(System::Core::JobPriority::High);
                const std::size_t aNorm = js.GetActiveJobCount(System::Core::JobPriority::Normal);
                const std::size_t aLow = js.GetActiveJobCount(System::Core::JobPriority::Low);
                const std::size_t activeTotal = aHigh + aNorm + aLow;
                const std::size_t queuedTotal = static_cast<std::size_t>(qHigh) + qNorm + qLow;
                const Engine::u64 totalCompleted = js.GetTotalJobsCompleted();
                const Engine::u64 totalStolen = js.GetTotalJobsStolen();

                // Update Jobs/sec throughput & utilization history
                m_jobsPerSecAccumTime += std::max(0.001f, deltaTimeSec);
                if (m_jobsPerSecAccumTime >= 0.35f)
                {
                    const Engine::u64 deltaDone = (totalCompleted >= m_lastCompletedJobs) ? (totalCompleted - m_lastCompletedJobs) : 0u;
                    m_measuredJobsPerSec = static_cast<float>(deltaDone) / m_jobsPerSecAccumTime;
                    m_lastCompletedJobs = totalCompleted;
                    m_jobsPerSecAccumTime = 0.0f;
                }

                const auto snapshots = js.SampleWorkerSnapshots();
                float avgUsage = 0.0f;
                for (const auto& sn : snapshots) avgUsage += sn.UsageRatio;
                if (!snapshots.empty()) avgUsage /= static_cast<float>(snapshots.size());

                const float util = (workers > 0u)
                    ? std::max(avgUsage, std::clamp(static_cast<float>(activeTotal) / static_cast<float>(workers), 0.0f, 1.0f))
                    : 0.0f;
                if (!m_pauseCapture)
                {
                    m_jobUtilHistory[m_jobUtilOffset] = util * 100.0f;
                    m_jobUtilOffset = (m_jobUtilOffset + 1u) % m_jobUtilHistory.size();
                }

                // Top KPI summary line
                ImGui::Text(
                    "ワーカー: %zu スレッド  |  実行中: %zu  |  待機キュー: %zu  |  Peak同時稼働: %zu  |  累計完了: %llu  |  Work-Steal: %llu  |  %.0f jobs/s",
                    workers,
                    activeTotal,
                    queuedTotal,
                    js.GetPeakActiveWorkerCount(),
                    static_cast<unsigned long long>(totalCompleted),
                    static_cast<unsigned long long>(totalStolen),
                    m_measuredJobsPerSec);

                ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.40f, 1.0f), "High   実行:%zu / 待機:%u", aHigh, qHigh);
                ImGui::SameLine(0.0f, 20.0f);
                ImGui::TextColored(ImVec4(0.38f, 0.82f, 1.0f, 1.0f), "Normal 実行:%zu / 待機:%u", aNorm, qNorm);
                ImGui::SameLine(0.0f, 20.0f);
                ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.85f, 1.0f), "Low    実行:%zu / 待機:%u (上限 %zu スレッド)", aLow, qLow, js.GetMaxLowPriorityThreads());
                ImGui::SameLine(0.0f, 20.0f);
                if (ImGui::SmallButton("ピーク & 統計リセット"))
                {
                    js.ResetTelemetryStats();
                    m_lastCompletedJobs = 0;
                    m_measuredJobsPerSec = 0.0f;
                    m_jobBenchmarkResult.clear();
                }

                // Utilization bar + rolling history graph side-by-side
                char utilBuf[64]{};
                std::snprintf(utilBuf, sizeof(utilBuf), "全体並列稼働率: %.1f%% (%zu / %zu)", util * 100.0f, activeTotal, workers);
                const ImVec4 utilCol = (util > 0.75f)
                    ? ImVec4(0.24f, 0.90f, 0.46f, 1.0f)
                    : (util > 0.15f ? ImVec4(0.28f, 0.74f, 0.96f, 1.0f) : ImVec4(0.38f, 0.44f, 0.54f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, utilCol);
                ImGui::ProgressBar(util, ImVec2(280.0f, 18.0f), utilBuf);
                ImGui::PopStyleColor();
                ImGui::SameLine();
                ImGui::PlotLines(
                    "##JobUtilHistory",
                    m_jobUtilHistory.data(),
                    static_cast<int>(m_jobUtilHistory.size()),
                    static_cast<int>(m_jobUtilOffset),
                    "稼働率履歴 (0-100%)",
                    0.0f,
                    100.0f,
                    ImVec2(-1.0f, 26.0f));

                // Thread pool resize & stress/benchmark toolbar
                if (m_targetWorkerThreads <= 0)
                {
                    m_targetWorkerThreads = std::max(1, static_cast<int>(workers));
                }
                ImGui::SetNextItemWidth(160.0f);
                ImGui::SliderInt("##TargetThreads", &m_targetWorkerThreads, 1, 32, "スレッド数: %d");
                ImGui::SameLine();
                if (ImGui::Button("再起動して適用"))
                {
                    js.Restart(static_cast<std::size_t>(m_targetWorkerThreads));
                    m_jobBenchmarkResult = "スレッドプールを " + std::to_string(m_targetWorkerThreads) + " スレッドで再起動しました";
                }
                ImGui::SameLine(0.0f, 14.0f);
                if (ImGui::Button("通常負荷テスト (全コア)"))
                {
                    const std::size_t numJobs = std::max<std::size_t>(8u, workers * 3u);
                    for (std::size_t i = 0; i < numJobs; ++i)
                    {
                        js.PushJob([]()
                        {
                            volatile float acc = 0.0f;
                            for (int k = 0; k < 25000000; ++k) acc += std::sin(static_cast<float>(k) * 0.001f);
                        }, System::Core::JobPriority::Normal);
                    }
                    m_jobBenchmarkResult = "通常ストレステスト投入: " + std::to_string(numJobs) + " ジョブ";
                    ENGINE_LOG_INFO("JobSystem", m_jobBenchmarkResult);
                }
                ImGui::SameLine();
                if (ImGui::Button("優先度テスト (High割込)"))
                {
                    const std::size_t lowCount = std::max<std::size_t>(8u, workers);
                    for (std::size_t i = 0; i < lowCount; ++i)
                    {
                        js.PushJob([]()
                        {
                            volatile float acc = 0.0f;
                            for (int k = 0; k < 45000000; ++k) acc += std::cos(static_cast<float>(k) * 0.001f);
                        }, System::Core::JobPriority::Low);
                    }
                    for (int i = 0; i < 6; ++i)
                    {
                        js.PushJob([]()
                        {
                            volatile float acc = 0.0f;
                            for (int k = 0; k < 12000000; ++k) acc += std::sin(static_cast<float>(k) * 0.002f);
                        }, System::Core::JobPriority::High);
                    }
                    m_jobBenchmarkResult = "Low重タスク(" + std::to_string(lowCount) + "件・帯域制限) + High緊急タスク(6件)を投入";
                    ENGINE_LOG_INFO("JobSystem", m_jobBenchmarkResult);
                }
                ImGui::SameLine();
                if (ImGui::Button("Work-Steal計測 (ParallelFor)"))
                {
                    const Engine::u64 stealsBefore = js.GetTotalJobsStolen();
                    js.PushJob([stealsBefore]()
                    {
                        const auto t0 = std::chrono::steady_clock::now();
                        System::Core::JobSystem::Instance().ParallelFor(256u, [](std::size_t idx)
                        {
                            // Deliberately uneven workload so fast workers steal remaining chunks from slow ones!
                            const int iters = (idx % 4u == 0u) ? 4000000 : 800000;
                            volatile float acc = 0.0f;
                            for (int k = 0; k < iters; ++k) acc += std::sin(static_cast<float>(k + idx) * 0.001f);
                        }, 1u, System::Core::JobPriority::Normal);
                        const auto t1 = std::chrono::steady_clock::now();
                        const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                        const Engine::u64 stealsDelta = System::Core::JobSystem::Instance().GetTotalJobsStolen() - stealsBefore;
                        ENGINE_LOG_INFO(
                            "JobSystem",
                            "ParallelFor(256 uneven tasks) completed in " + std::to_string(static_cast<int>(ms)) +
                            " ms (Work-Steals: +" + std::to_string(stealsDelta) + ")");
                    }, System::Core::JobPriority::High);
                    m_jobBenchmarkResult = "不均一256タスクのParallelFor計測を実行中 (結果はログに出力)";
                }

                if (!m_jobBenchmarkResult.empty())
                {
                    ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.62f, 1.0f), "● %s", m_jobBenchmarkResult.c_str());
                }

                ImGui::Separator();
                ImGui::TextDisabled("■ スレッド別 リアルタイムCPU稼働プロファイラ (緑:Normal / 赤:High / 紫:Low / 灰:IDLE)");

                // Compact 2-column scrollable per-worker table so all 16+ cores are immediately readable!
                if (ImGui::BeginChild("##JobWorkerGrid", ImVec2(0.0f, 0.0f), true))
                {
                    const int numCols = (ImGui::GetContentRegionAvail().x > 700.0f) ? 2 : 1;
                    if (ImGui::BeginTable("##WorkerPerfTable", numCols, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV))
                    {
                        const std::size_t rows = (snapshots.size() + static_cast<std::size_t>(numCols) - 1u) / static_cast<std::size_t>(numCols);
                        for (std::size_t r = 0; r < rows; ++r)
                        {
                            ImGui::TableNextRow();
                            for (int c = 0; c < numCols; ++c)
                            {
                                ImGui::TableNextColumn();
                                const std::size_t idx = (numCols == 2) ? (r + static_cast<std::size_t>(c) * rows) : r;
                                if (idx >= snapshots.size()) continue;

                                const auto& sn = snapshots[idx];
                                const char* stateTag = "IDLE";
                                ImVec4 barCol(0.32f, 0.36f, 0.44f, 0.90f);
                                if (sn.IsActive)
                                {
                                    if (sn.ActivePriority == 0)
                                    {
                                        stateTag = "HIGH";
                                        barCol = ImVec4(0.95f, 0.34f, 0.32f, 1.0f);
                                    }
                                    else if (sn.ActivePriority == 2)
                                    {
                                        stateTag = "LOW ";
                                        barCol = ImVec4(0.70f, 0.46f, 0.95f, 1.0f);
                                    }
                                    else
                                    {
                                        stateTag = "NORM";
                                        barCol = ImVec4(0.22f, 0.84f, 0.44f, 1.0f);
                                    }
                                }
                                else if (sn.UsageRatio > 0.05f)
                                {
                                    barCol = ImVec4(0.24f, 0.66f, 0.88f, 0.95f);
                                }

                                char lbl[96]{};
                                std::snprintf(
                                    lbl, sizeof(lbl),
                                    "W#%02d [%s] %4.0f%%  (完了:%llu / Steal:%llu / Q:%u)",
                                    sn.WorkerId,
                                    stateTag,
                                    sn.UsageRatio * 100.0f,
                                    static_cast<unsigned long long>(sn.CompletedJobs),
                                    static_cast<unsigned long long>(sn.StolenJobs),
                                    sn.QueuedLocal);

                                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barCol);
                                ImGui::ProgressBar(std::clamp(sn.UsageRatio, 0.0f, 1.0f), ImVec2(-1.0f, 16.0f), lbl);
                                ImGui::PopStyleColor();
                            }
                        }
                        ImGui::EndTable();
                    }
                }
                ImGui::EndChild();

                ImGui::EndTabItem();
            }

            //=================================================================
            // SUB-TAB 3: Render Stats (DrawCalls / Triangles / Culling)
            //=================================================================
            if (ImGui::BeginTabItem("レンダリング統計 (Render Stats)"))
            {
                ImVec4 dcColor(0.30f, 0.96f, 0.45f, 1.0f);
                const char* dcLevel = "良好 (Good)";
                if (renderStats.DrawCalls > 500u)
                {
                    dcColor = ImVec4(1.0f, 0.32f, 0.32f, 1.0f);
                    dcLevel = "高負荷 (Critical)";
                }
                else if (renderStats.DrawCalls > 250u)
                {
                    dcColor = ImVec4(1.0f, 0.82f, 0.24f, 1.0f);
                    dcLevel = "注意 (Warning)";
                }

                ImGui::TextColored(dcColor, "● ドローコール総数: %u [%s]", renderStats.DrawCalls, dcLevel);
                ImGui::SameLine(0.0f, 20.0f);
                ImGui::Text("|  三角形数: %u  |  インスタンスバッチ: %u", renderStats.Triangles, renderStats.InstancedBatches);

                char dcOverlay[64]{};
                std::snprintf(dcOverlay, sizeof(dcOverlay), "DrawCalls: %u", renderStats.DrawCalls);
                ImGui::PlotLines(
                    "##DrawCallPlot",
                    m_drawCallHistory.data(),
                    static_cast<int>(m_drawCallHistory.size()),
                    static_cast<int>(m_drawCallOffset),
                    dcOverlay,
                    0.0f,
                    300.0f,
                    ImVec2(-1.0f, 52.0f));

                const Engine::u32 totalChecked = renderStats.RenderedEntities + renderStats.CulledEntities;
                const float cullRatio = (totalChecked > 0u)
                    ? (static_cast<float>(renderStats.CulledEntities) / static_cast<float>(totalChecked))
                    : 0.0f;
                char cullLabel[96]{};
                std::snprintf(
                    cullLabel, sizeof(cullLabel),
                    "視錐台カリング: 描画 %u / 除外 %u (%.1f%% 削減)",
                    renderStats.RenderedEntities,
                    renderStats.CulledEntities,
                    cullRatio * 100.0f);
                ImGui::ProgressBar(cullRatio, ImVec2(-1.0f, 16.0f), cullLabel);

                bool shadows = renderPipeline.AreShadowsEnabled();
                if (ImGui::Checkbox("影 (PCF ShadowMap)", &shadows)) renderPipeline.SetShadowsEnabled(shadows);
                ImGui::SameLine();
                bool bloom = renderPipeline.GetPostProcess().GetSettings().BloomEnabled;
                if (ImGui::Checkbox("HDRブルーム", &bloom)) renderPipeline.GetPostProcess().GetSettings().BloomEnabled = bloom;
                ImGui::SameLine();
                bool grid = renderPipeline.IsGridVisible();
                if (ImGui::Checkbox("グリッド", &grid)) renderPipeline.SetShowGrid(grid);

                ImGui::EndTabItem();
            }

            //=================================================================
            // SUB-TAB 4: Physics / Colliders & Live 3D Raycast Tester
            //=================================================================
            if (ImGui::BeginTabItem("物理・レイ判定 (Physics & Raycast)"))
            {
                std::size_t staticCols = 0;
                std::size_t dynamicCols = 0;
                std::size_t combatUnits = 0;
                for (const auto& e : world.GetEntities())
                {
                    if (!e.Active) continue;
                    if (e.BoxCollider.Enabled)
                    {
                        if (e.BoxCollider.IsStatic) ++staticCols;
                        else ++dynamicCols;
                    }
                    if (e.Combat.Enabled) ++combatUnits;
                }

                ImGui::TextColored(
                    ImVec4(0.35f, 0.94f, 0.55f, 1.0f),
                    "■ コライダー統計: 静的Box %zu  |  動的Box %zu  |  戦闘ユニット(HurtBox) %zu",
                    staticCols, dynamicCols, combatUnits);

                ImGui::Separator();
                ImGui::DragFloat3("レイ始点", &m_rayOrigin.X, 0.1f);
                ImGui::DragFloat3("レイ方向", &m_rayDir.X, 0.05f);
                ImGui::DragFloat("最大距離 (m)", &m_rayMaxDist, 0.5f, 1.0f, 500.0f);

                if (ImGui::Button("カメラ位置から前方へレイ発射"))
                {
                    m_rayOrigin = sceneCamera.Position;
                    m_rayDir = sceneCamera.GetForward();
                    System::Math::Vector3 hitPt{};
                    float hitDist = 0.0f;
                    std::string hitName;
                    m_lastRayStart = m_rayOrigin;
                    m_hasRayDebug = true;
                    if (RaycastWorldMeshes(world, renderPipeline.GetMeshLibrary(), m_rayOrigin, m_rayDir, m_rayMaxDist, hitPt, hitDist, hitName))
                    {
                        m_lastRayHit = true;
                        m_lastRayEnd = hitPt;
                        char buf[160]{};
                        std::snprintf(buf, sizeof(buf), "HIT! [%s] 距離 %.2fm (%.1f, %.1f, %.1f)", hitName.c_str(), hitDist, hitPt.X, hitPt.Y, hitPt.Z);
                        m_lastRayMessage = buf;
                    }
                    else
                    {
                        m_lastRayHit = false;
                        m_lastRayEnd = {
                            m_rayOrigin.X + m_rayDir.X * m_rayMaxDist,
                            m_rayOrigin.Y + m_rayDir.Y * m_rayMaxDist,
                            m_rayOrigin.Z + m_rayDir.Z * m_rayMaxDist
                        };
                        m_lastRayMessage = "MISS (範囲内にメッシュ交差なし)";
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("指定座標から発射"))
                {
                    System::Math::Vector3 hitPt{};
                    float hitDist = 0.0f;
                    std::string hitName;
                    m_lastRayStart = m_rayOrigin;
                    m_hasRayDebug = true;
                    if (RaycastWorldMeshes(world, renderPipeline.GetMeshLibrary(), m_rayOrigin, m_rayDir, m_rayMaxDist, hitPt, hitDist, hitName))
                    {
                        m_lastRayHit = true;
                        m_lastRayEnd = hitPt;
                        char buf[160]{};
                        std::snprintf(buf, sizeof(buf), "HIT! [%s] 距離 %.2fm", hitName.c_str(), hitDist);
                        m_lastRayMessage = buf;
                    }
                    else
                    {
                        m_lastRayHit = false;
                        m_lastRayEnd = {
                            m_rayOrigin.X + m_rayDir.X * m_rayMaxDist,
                            m_rayOrigin.Y + m_rayDir.Y * m_rayMaxDist,
                            m_rayOrigin.Z + m_rayDir.Z * m_rayMaxDist
                        };
                        m_lastRayMessage = "MISS";
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("レイ表示消去"))
                {
                    m_hasRayDebug = false;
                }

                ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.32f, 1.0f), "結果: %s", m_lastRayMessage.c_str());
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();
    }

    void ProfilerWindow::DrawConsole(
        const std::function<void()>& bakeNavCallback,
        const std::function<void()>& validateDataCallback)
    {
        if (!ImGui::Begin(WinId::OutputLog))
        {
            ImGui::End();
            return;
        }

        const auto entries = System::Core::Logger::Get().GetHistorySnapshot();
        std::size_t warnCount = 0;
        std::size_t errCount = 0;
        for (const auto& e : entries)
        {
            if (e.Level == System::Core::LogLevel::Warning) ++warnCount;
            else if (e.Level == System::Core::LogLevel::Error || e.Level == System::Core::LogLevel::Fatal) ++errCount;
        }

        if (ImGui::Button("クリア"))
        {
            System::Core::Logger::Get().ClearHistory();
        }
        ImGui::SameLine();
        ImGui::Checkbox("自動スクロール", &m_autoScrollLogs);
        ImGui::SameLine(0.0f, 12.0f);

        // Quick severity filter pills with live counts
        auto pill = [&](const char* label, int mode, const ImVec4& activeCol)
        {
            const bool active = (m_logFilterMode == mode);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, activeCol);
            if (ImGui::SmallButton(label)) m_logFilterMode = mode;
            if (active) ImGui::PopStyleColor();
        };

        char allLbl[32]{};
        char warnLbl[32]{};
        char errLbl[32]{};
        std::snprintf(allLbl, sizeof(allLbl), "All (%zu)", entries.size());
        std::snprintf(warnLbl, sizeof(warnLbl), "Warn (%zu)", warnCount);
        std::snprintf(errLbl, sizeof(errLbl), "Error (%zu)", errCount);

        pill(allLbl, 0, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
        ImGui::SameLine(0.0f, 4.0f);
        pill("Info+", 1, ImVec4(0.20f, 0.56f, 0.36f, 1.0f));
        ImGui::SameLine(0.0f, 4.0f);
        pill(warnLbl, 2, ImVec4(0.76f, 0.56f, 0.12f, 1.0f));
        ImGui::SameLine(0.0f, 4.0f);
        pill(errLbl, 3, ImVec4(0.78f, 0.22f, 0.22f, 1.0f));

        ImGui::SameLine(0.0f, 12.0f);
        ImGui::SetNextItemWidth(190.0f);
        ImGui::InputTextWithHint("##LogSearch", "ログ絞り込み...", m_logSearch, sizeof(m_logSearch));

        ImGui::Separator();

        const float logH = std::max(60.0f, ImGui::GetContentRegionAvail().y - 28.0f);
        const std::string qLower = ToLowerCopy(m_logSearch);

        if (ImGui::BeginChild("##ConsoleScrollRegion", ImVec2(0.0f, logH), true, ImGuiWindowFlags_HorizontalScrollbar))
        {
            for (const auto& e : entries)
            {
                if (m_logFilterMode == 1 && static_cast<int>(e.Level) < static_cast<int>(System::Core::LogLevel::Info)) continue;
                if (m_logFilterMode == 2 && static_cast<int>(e.Level) < static_cast<int>(System::Core::LogLevel::Warning)) continue;
                if (m_logFilterMode == 3 && static_cast<int>(e.Level) < static_cast<int>(System::Core::LogLevel::Error)) continue;

                if (!qLower.empty())
                {
                    if (ToLowerCopy(e.Message).find(qLower) == std::string::npos &&
                        ToLowerCopy(e.Category).find(qLower) == std::string::npos)
                    {
                        continue;
                    }
                }

                ImVec4 color(0.86f, 0.88f, 0.92f, 1.0f);
                switch (e.Level)
                {
                case System::Core::LogLevel::Warning: color = ImVec4(1.0f, 0.82f, 0.26f, 1.0f); break;
                case System::Core::LogLevel::Error:
                case System::Core::LogLevel::Fatal:   color = ImVec4(1.0f, 0.36f, 0.34f, 1.0f); break;
                case System::Core::LogLevel::Debug:
                case System::Core::LogLevel::Trace:   color = ImVec4(0.58f, 0.72f, 0.86f, 1.0f); break;
                default: break;
                }

                ImGui::TextColored(
                    color,
                    "[%s][%s][%s] %s",
                    e.Timestamp.c_str(),
                    System::Core::Logger::LevelToString(e.Level),
                    e.Category.c_str(),
                    e.Message.c_str());
            }

            if (m_autoScrollLogs && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
            {
                ImGui::SetScrollHereY(1.0f);
            }
        }
        ImGui::EndChild();

        // Interactive command input bar
        ImGui::SetNextItemWidth(-76.0f);
        const bool submitted = ImGui::InputTextWithHint(
            "##ConsoleCmdInput",
            "コマンド入力 (help / clear / bake_nav / nav_debug / validate)",
            m_consoleCmd,
            sizeof(m_consoleCmd),
            ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((ImGui::Button("実行", ImVec2(-1.0f, 0.0f)) || submitted) && m_consoleCmd[0] != '\0')
        {
            const std::string cmd = ToLowerCopy(m_consoleCmd);
            if (cmd == "clear")
            {
                System::Core::Logger::Get().ClearHistory();
            }
            else if (cmd == "help")
            {
                ENGINE_LOG_INFO("Console", "Commands: help | clear | bake_nav | nav_debug | validate");
            }
            else if (cmd == "bake_nav")
            {
                if (bakeNavCallback) bakeNavCallback();
            }
            else if (cmd == "nav_debug")
            {
                auto& nav = Engine::AI::NavigationSystem::Instance();
                nav.SetDebugDrawNavMesh(!nav.IsDebugDrawNavMeshEnabled());
                ENGINE_LOG_INFO("Console", std::string("NavMesh Debug Draw: ") + (nav.IsDebugDrawNavMeshEnabled() ? "ON" : "OFF"));
            }
            else if (cmd == "validate")
            {
                if (validateDataCallback) validateDataCallback();
            }
            else
            {
                ENGINE_LOG_WARN("Console", "Unknown command: " + cmd + " (type 'help')");
            }
            m_consoleCmd[0] = '\0';
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
