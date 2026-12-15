#include "Editor/Panels/NavigationPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "Engine/AI/NavigationSystem.h"
#include "System/Core/Logger.h"

#include <imgui.h>

#include <cmath>
#include <cstdio>
#include <filesystem>

namespace Editor
{
    void NavigationWindow::Draw(
        Engine::Scene::World& world,
        Engine::Rendering::RenderPipeline& renderPipeline,
        const std::filesystem::path& defaultNavCachePath)
    {
        if (!ImGui::Begin(WinId::Navigation))
        {
            ImGui::End();
            return;
        }

        auto& nav = Engine::AI::NavigationSystem::Instance();
        auto& settings = nav.GetSettings();

        // Top controls (FrameworkDx12 style!)
        bool drawNav = nav.IsDebugDrawNavMeshEnabled();
        if (ImGui::Checkbox("ナビメッシュを表示 (デバッグ描画)", &drawNav))
        {
            nav.SetDebugDrawNavMesh(drawNav);
        }
        ImGui::SameLine(0.0f, 18.0f);
        bool drawPaths = nav.IsDebugDrawAgentPathsEnabled();
        if (ImGui::Checkbox("敵AIの移動経路を表示", &drawPaths))
        {
            nav.SetDebugDrawAgentPaths(drawPaths);
        }

        // Big Orange Bake Button / Progress Bar
        if (nav.IsBaking())
        {
            const std::string status = nav.GetBakeStatus();
            ImGui::ProgressBar(nav.GetBakeProgress(), ImVec2(-1.0f, 32.0f), status.c_str());
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.88f, 0.44f, 0.04f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.98f, 0.54f, 0.14f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.74f, 0.34f, 0.02f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            if (ImGui::Button("ナビメッシュを手動ベイク (Bake NavMesh)", ImVec2(-1.0f, 32.0f)))
            {
                nav.SetDebugDrawNavMesh(true);
                world.UpdateTransforms();
                nav.BakeAsync(world, renderPipeline.GetMeshLibrary(), [this, defaultNavCachePath](bool ok)
                {
                    if (ok)
                    {
                        Engine::AI::NavigationSystem::Instance().SaveNavMesh(defaultNavCachePath);
                        m_statusMessage = "ベイク完了＆キャッシュ保存: " + defaultNavCachePath.filename().string();
                    }
                    else
                    {
                        m_statusMessage = "ベイク失敗: " + Engine::AI::NavigationSystem::Instance().GetBakeStatus();
                    }
                });
            }
            ImGui::PopStyleColor(4);
        }

        // Status & Metrics row
        if (nav.HasNavMesh())
        {
            ImGui::TextColored(
                ImVec4(0.25f, 0.94f, 0.48f, 1.0f),
                "● NavMesh 構築済み (ポリゴン: %d | 頂点: %d | 入力三角面: %d | %.0f ms)",
                nav.GetPolygonCount(),
                nav.GetVertexCount(),
                nav.GetInputTriangleCount(),
                nav.GetLastBakeTimeMs());
        }
        else
        {
            ImGui::TextDisabled("NavMesh 未構築 (上のオレンジのボタンからベイクしてください)");
        }

        // Cache Save / Load / Clear + Pathfind Test row
        if (ImGui::Button("キャッシュ保存 (Save)", ImVec2(0.0f, 24.0f)))
        {
            if (nav.SaveNavMesh(defaultNavCachePath))
            {
                m_statusMessage = "キャッシュを保存しました: " + defaultNavCachePath.generic_string();
                ENGINE_LOG_INFO("Navigation", m_statusMessage);
            }
            else
            {
                m_statusMessage = "保存失敗 (先にNavMeshをベイクしてください)";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("キャッシュ復元 (Load)", ImVec2(0.0f, 24.0f)))
        {
            if (nav.LoadNavMesh(defaultNavCachePath))
            {
                nav.SetDebugDrawNavMesh(true);
                m_statusMessage = "キャッシュから復元しました: " + defaultNavCachePath.filename().string();
            }
            else
            {
                m_statusMessage = "キャッシュファイルが見つかりません";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("クリア (Clear)", ImVec2(0.0f, 24.0f)))
        {
            nav.Clear();
            m_testPath.clear();
            m_showTestPath = false;
            m_statusMessage = "NavMeshをクリアしました";
        }
        ImGui::SameLine(0.0f, 16.0f);
        if (ImGui::Button("経路探索テスト (Player→敵)", ImVec2(0.0f, 24.0f)))
        {
            const auto* player = world.FindEntityByName("PlayerCharacter");
            const Engine::Scene::EntityRecord* nearestEnemy = nullptr;
            float bestDistSq = 1e18f;
            if (player)
            {
                for (const auto& e : world.GetEntities())
                {
                    if (!e.Active || !e.EnemyAI.Enabled || e.Combat.IsDead) continue;
                    const float dx = e.Transform.Position.X - player->Transform.Position.X;
                    const float dz = e.Transform.Position.Z - player->Transform.Position.Z;
                    const float d2 = dx * dx + dz * dz;
                    if (d2 < bestDistSq)
                    {
                        bestDistSq = d2;
                        nearestEnemy = &e;
                    }
                }
            }
            if (player && nearestEnemy && nav.FindPath(nearestEnemy->Transform.Position, player->Transform.Position, m_testPath))
            {
                m_showTestPath = true;
                float totalLen = 0.0f;
                for (std::size_t i = 1; i < m_testPath.size(); ++i)
                {
                    const float dx = m_testPath[i].X - m_testPath[i - 1].X;
                    const float dy = m_testPath[i].Y - m_testPath[i - 1].Y;
                    const float dz = m_testPath[i].Z - m_testPath[i - 1].Z;
                    totalLen += std::sqrt(dx * dx + dy * dy + dz * dz);
                }
                char buf[160]{};
                std::snprintf(buf, sizeof(buf), "経路OK [%s→Player]: %zu点 / 距離 %.1fm", nearestEnemy->Name.c_str(), m_testPath.size(), totalLen);
                m_statusMessage = buf;
            }
            else
            {
                m_testPath.clear();
                m_showTestPath = false;
                m_statusMessage = "経路探索に失敗しました (NavMesh未構築または到達不能)";
            }
        }

        if (!m_statusMessage.empty())
        {
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::TextColored(ImVec4(0.45f, 0.88f, 1.0f, 1.0f), "%s", m_statusMessage.c_str());
        }

        // Draw test path in 3D if active
        if (m_showTestPath && m_testPath.size() >= 2u)
        {
            auto& dbg = renderPipeline.GetDebugPass();
            for (std::size_t i = 0; i + 1 < m_testPath.size(); ++i)
            {
                const System::Math::Vector3 a{ m_testPath[i].X, m_testPath[i].Y + 0.30f, m_testPath[i].Z };
                const System::Math::Vector3 b{ m_testPath[i + 1].X, m_testPath[i + 1].Y + 0.30f, m_testPath[i + 1].Z };
                dbg.DrawLine(a, b, { 0.20f, 1.0f, 0.35f, 1.0f }, false);
                dbg.DrawSphere(a, 0.16f, { 1.0f, 0.85f, 0.15f, 0.95f }, 8, false);
            }
            const auto& last = m_testPath.back();
            dbg.DrawSphere({ last.X, last.Y + 0.30f, last.Z }, 0.25f, { 1.0f, 0.22f, 0.20f, 1.0f }, 10, false);
        }

        std::error_code ec;
        if (std::filesystem::exists(defaultNavCachePath, ec))
        {
            ImGui::TextColored(ImVec4(0.42f, 0.90f, 0.48f, 1.0f), "● キャッシュ保存済み: %s", defaultNavCachePath.generic_string().c_str());
        }

        // Collapsible Recast Build Settings
        if (ImGui::CollapsingHeader("ベイク詳細設定 (NavMesh Build Settings)"))
        {
            if (ImGui::BeginTable("##NavSettingsTbl", 2, ImGuiTableFlags_SizingStretchSame))
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::DragFloat("エージェント半径 (m)", &settings.AgentRadius, 0.02f, 0.15f, 2.0f, "%.2f");
                ImGui::DragFloat("エージェント身長 (m)", &settings.AgentHeight, 0.05f, 0.5f, 5.0f, "%.2f");
                ImGui::DragFloat("乗り越え段差 (m)", &settings.AgentMaxClimb, 0.05f, 0.1f, 2.5f, "%.2f");

                ImGui::TableNextColumn();
                ImGui::DragFloat("最大登坂傾斜 (度)", &settings.AgentMaxSlope, 1.0f, 15.0f, 80.0f, "%.1f");
                ImGui::DragFloat("ボクセル幅 CellSize", &settings.CellSize, 0.01f, 0.08f, 0.60f, "%.2f");
                ImGui::DragFloat("ボクセル高 CellHeight", &settings.CellHeight, 0.01f, 0.04f, 0.30f, "%.2f");
                ImGui::EndTable();
            }
            if (ImGui::SmallButton("デフォルト設定に戻す"))
            {
                settings = Engine::AI::NavMeshBuildSettings{};
            }
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
