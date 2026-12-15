#include "Editor/EditorApplication.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "Engine/AI/NavigationSystem.h"
#include "System/Core/Logger.h"
#include "Engine/Scene/SceneSerializer.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>

namespace Editor
{
    namespace
    {
        const char* WorkspaceDisplayName(EditorWorkspace ws) noexcept
        {
            switch (ws)
            {
            case EditorWorkspace::LevelDesign:  return "1. ステージ制作";
            case EditorWorkspace::ActionStudio: return "2. アクション・戦闘";
            case EditorWorkspace::TestLab:      return "3. 実験室 (テスト)";
            case EditorWorkspace::VFXLab:       return "4. VFX・見た目";
            default:                            return "ワークスペース";
            }
        }
    } // namespace

    EditorApplication::~EditorApplication()
    {
        Shutdown();
    }

    bool EditorApplication::Initialize(
        System::RHI::GraphicsDevice& graphicsDevice,
        const std::filesystem::path& defaultScenePath,
        const std::filesystem::path& timelinesDir,
        const std::filesystem::path& defaultTimelinePath)
    {
        m_graphicsDevice = &graphicsDevice;
        m_defaultScenePath = defaultScenePath;

        m_timelineWindow.Initialize(timelinesDir, defaultTimelinePath);
        m_initialized = true;
        ENGINE_LOG_INFO("Editor", "Integrated Editor (ImGui Docking + Asset Browser + Timeline + VFX Editor) initialized.");
        return true;
    }

    void EditorApplication::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        m_graphicsDevice = nullptr;
        m_initialized = false;
    }

    bool EditorApplication::WantsMouseCapture() const noexcept
    {
        if (!m_initialized)
        {
            return false;
        }
        return ImGui::GetIO().WantCaptureMouse || ImGuizmo::IsUsing();
    }

    void EditorApplication::UpdateCameraInput(
        const System::Platform::InputDevice& input,
        Engine::f32 deltaTimeSec,
        Engine::Rendering::SceneCamera& sceneCamera)
    {
        if (!m_initialized)
        {
            return;
        }

        const ImGuiIO& io = ImGui::GetIO();

        // Seamless Game <-> Editor toggle via Tab (guarded against Alt+Tab and text input fields)
        if (!input.IsKeyDown(VK_MENU) && !io.WantTextInput &&
            input.IsActionTriggered("ToggleEditor", VK_TAB))
        {
            ToggleEditorOverlayInPlay();
            ENGINE_LOG_INFO("Editor",
                m_isPlayMode
                    ? (m_showEditorOverlayInPlay ? "In-Game Editor OPENED (Tab)." : "In-Game Editor CLOSED (Tab) -> Back to Game.")
                    : "Switched to Editor Mode.");
            return;
        }

        if (m_isPlayMode)
        {
            if (input.IsKeyTriggered(VK_F5))
            {
                m_isPaused = !m_isPaused;
                m_pausedByAutoOverlay = false;
                ENGINE_LOG_INFO("PIE", m_isPaused ? "Simulation PAUSED (F5). Press F6 to Step +1F." : "Simulation RESUMED (F5).");
            }
            if (input.IsKeyTriggered(VK_F6))
            {
                m_isPaused = true;
                m_pausedByAutoOverlay = false;
                m_stepOneFrame = true;
            }
            if (input.IsKeyTriggered(VK_F7))
            {
                m_isEjectCamera = !m_isEjectCamera;
                ENGINE_LOG_INFO("PIE", m_isEjectCamera ? "Eject Free Camera ON (F7): WASD + RMB to inspect!" : "Possessed TPS Game Camera (F7).");
            }
            if (!m_isEjectCamera)
            {
                return;
            }
        }

        const bool rmbDown = input.IsMouseDown(System::Platform::MouseButton::Right);
        const bool rmbTriggered = input.IsMouseTriggered(System::Platform::MouseButton::Right);

        if (rmbTriggered && !io.WantCaptureMouse && !ImGuizmo::IsUsing())
        {
            m_cameraDragActive = true;
        }
        if (!rmbDown)
        {
            m_cameraDragActive = false;
        }

        const bool allowMouseLook = m_cameraDragActive;
        const bool allowKeyboardMove = m_cameraDragActive || (!io.WantTextInput && !io.WantCaptureKeyboard);
        const bool allowWheelSpeed = m_cameraDragActive || !io.WantCaptureMouse;

        sceneCamera.UpdateFreeCamera(input, deltaTimeSec, allowMouseLook, allowKeyboardMove, allowWheelSpeed);

        if (!m_cameraDragActive && !io.WantTextInput)
        {
            if (input.IsKeyTriggered('1')) m_gizmoOperation = 0; // Translate
            if (input.IsKeyTriggered('2')) m_gizmoOperation = 1; // Rotate
            if (input.IsKeyTriggered('3')) m_gizmoOperation = 2; // Scale
        }
    }

    void EditorApplication::BeginFrame()
    {
        if (!m_initialized)
        {
            return;
        }
        ImGuizmo::BeginFrame();
    }

    void EditorApplication::DrawUI(
        float deltaTimeSec,
        float smoothedFPS,
        System::RHI::GraphicsDevice& graphicsDevice,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Rendering::SceneCamera& sceneCamera,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager,
        const Engine::Serialization::MasterDataManager& masterData,
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Game::EnemyAISystem& enemyAISystem,
        Engine::Serialization::PlayerControlsConfig& playerControls,
        System::Platform::InputDevice& inputManager,
        Game::PlayerBase& player,
        Game::TrainingDecoySystem& decoySystem,
        const Game::PlayHUDContext& playHUD)
    {
        if (!m_initialized)
        {
            return;
        }

        if (!m_vfxEditorInitialized)
        {
            m_vfxEditorWindow.Initialize(renderPipeline.GetParticlePass());
            m_vfxEditorInitialized = true;
        }
        if (!m_labCallbacksWired)
        {
            m_testLabWindow.SetEnterPlayCallback([this](bool enterPlay, bool startFromTitle)
            {
                m_isPlayMode = enterPlay;
                m_isPaused = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = false;
                if (m_playModeCallback) m_playModeCallback(enterPlay, startFromTitle);
            });
            m_vfxEditorWindow.SetExitPlayCallback([this]()
            {
                if (m_isPlayMode)
                {
                    m_isPlayMode = false;
                    m_isPaused = false;
                    m_isEjectCamera = false;
                    m_showEditorOverlayInPlay = false;
                    if (m_playModeCallback) m_playModeCallback(false, false);
                }
            });
            m_labCallbacksWired = true;
        }

        m_actionStudioWindow.SetLaunchTestLabCallback([&](const std::string& charId)
        {
            m_workspace = EditorWorkspace::TestLab;
            m_layoutNeedsRebuild = true;
            m_testLabWindow.LaunchLabForCharacter(charId, characterLibrary, actionLibrary, world, sceneCamera, decoySystem, m_selectedEntity);
        });

        const ImGuiIO& io = ImGui::GetIO();
        if (!m_isPlayMode &&
            !m_vfxEditorWindow.IsInVFXLab() &&
            !m_testLabWindow.IsInTestLab() &&
            m_workspace != EditorWorkspace::VFXLab)
        {
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
            {
                Engine::Serialization::SceneSerializer::SaveScene(m_defaultScenePath, world, sceneCamera);
                auto& nav = Engine::AI::NavigationSystem::Instance();
                if (nav.HasNavMesh())
                {
                    auto navPath = m_defaultScenePath;
                    navPath.replace_extension(".navmesh");
                    nav.SaveNavMesh(navPath);
                }
            }
            if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_O, false))
            {
                if (Engine::Serialization::SceneSerializer::LoadScene(m_defaultScenePath, world, sceneCamera))
                {
                    m_selectedEntity = {};
                }
            }
        }

        const bool showEditorPanels = IsEditorOverlayVisible();
        bool rebuiltLayoutThisFrame = false;

        if (showEditorPanels)
        {
            DrawMainMenuBar(smoothedFPS, graphicsDevice, renderPipeline, sceneCamera, world, masterData, player);
        }

        if (showEditorPanels)
        {
            constexpr float kStatusBarHeight = 25.0f;
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            const ImVec2 dockPos = vp->WorkPos;
            const ImVec2 dockSize(vp->WorkSize.x, std::max(100.0f, vp->WorkSize.y - kStatusBarHeight));

            ImGui::SetNextWindowPos(dockPos);
            ImGui::SetNextWindowSize(dockSize);
            ImGui::SetNextWindowViewport(vp->ID);

            const ImGuiWindowFlags hostFlags =
                ImGuiWindowFlags_NoDocking |
                ImGuiWindowFlags_NoTitleBar |
                ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize |
                ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoBringToFrontOnFocus |
                ImGuiWindowFlags_NoNavFocus |
                ImGuiWindowFlags_NoBackground;

            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin("##MainDockHost", nullptr, hostFlags);
            ImGui::PopStyleVar(3);

            const ImGuiID dockspaceId = ImGui::GetID("MainEditorDockSpace");
            if (m_layoutNeedsRebuild)
            {
                BuildWorkspaceDockLayout(dockspaceId, dockSize.x, dockSize.y);
                m_layoutNeedsRebuild = false;
                rebuiltLayoutThisFrame = true;
            }
            ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);

            // Fit both 3D GPU RenderPipeline AND CombatHUD/Title UI strictly inside the Central Viewport node!
            if (ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(dockspaceId))
            {
                if (central->Size.x > 64.0f && central->Size.y > 64.0f)
                {
                    m_viewportX = central->Pos.x;
                    m_viewportY = central->Pos.y;
                    m_viewportW = central->Size.x;
                    m_viewportH = central->Size.y;
                    m_hasCustomViewport = true;
                    renderPipeline.SetViewportRect(
                        central->Pos.x - vp->Pos.x,
                        central->Pos.y - vp->Pos.y,
                        central->Size.x,
                        central->Size.y);
                }
            }
            ImGui::End();

            DrawBottomStatusBar(smoothedFPS, renderPipeline, world);
        }
        else
        {
            const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
            m_viewportX = mainViewport->Pos.x;
            m_viewportY = mainViewport->Pos.y;
            m_viewportW = mainViewport->Size.x;
            m_viewportH = mainViewport->Size.y;
            m_hasCustomViewport = false;
            renderPipeline.ClearViewportRect();
        }

        if (!m_isPlayMode)
        {
            DrawViewportGizmo(sceneCamera, world);
            InspectorWindow::DrawSelectedColliderDebug(m_selectedEntity, world, renderPipeline.GetDebugPass());
        }
        else
        {
            Game::PlayHUDContext fittedHUD = playHUD;
            fittedHUD.ViewportX = m_viewportX;
            fittedHUD.ViewportY = m_viewportY;
            fittedHUD.ViewportW = m_viewportW;
            fittedHUD.ViewportH = m_viewportH;
            fittedHUD.HasCustomViewport = m_hasCustomViewport;

            if (fittedHUD.FlowState == Game::GameFlowState::Playing ||
                fittedHUD.FlowState == Game::GameFlowState::StageClear ||
                fittedHUD.FlowState == Game::GameFlowState::GameOver)
            {
                Game::GameHUDRenderer::DrawCombatHUD(sceneCamera, world, fittedHUD);
            }
            Game::GameHUDRenderer::DrawGameFlowOverlays(fittedHUD, m_gameFlowActionCallback);

            // Live inspection gizmo & collider overlay while In-Game Editor is open
            if (showEditorPanels)
            {
                InspectorWindow::DrawSelectedColliderDebug(m_selectedEntity, world, renderPipeline.GetDebugPass());
                if (m_isPaused || m_isEjectCamera)
                {
                    DrawViewportGizmo(sceneCamera, world);
                }
            }
        }

        const bool showLevel = showEditorPanels && (m_workspace == EditorWorkspace::LevelDesign);
        const bool showAction = showEditorPanels && (m_workspace == EditorWorkspace::ActionStudio);
        const bool showLab = showEditorPanels && (m_workspace == EditorWorkspace::TestLab);
        const bool showVFX = showEditorPanels && (m_workspace == EditorWorkspace::VFXLab);

        if (showEditorPanels)
        {
            if (showLevel || showAction || showLab)
            {
                HierarchyWindow::Draw(m_isPlayMode, world, m_selectedEntity, m_meshPathInput, sizeof(m_meshPathInput));
            }
            if (showLevel || showAction || showLab)
            {
                m_assetBrowserWindow.Draw(m_isPlayMode, renderPipeline, world, m_selectedEntity, m_meshPathInput, sizeof(m_meshPathInput));
            }
            if (showLevel || showAction || showLab || showVFX)
            {
                InspectorWindow::Draw(
                    m_isPlayMode,
                    m_selectedEntity,
                    m_gizmoOperation,
                    m_gizmoMode,
                    m_meshPathInput,
                    sizeof(m_meshPathInput),
                    m_assetBrowserWindow.GetDiscoveredModels(),
                    m_timelineWindow,
                    graphicsDevice,
                    renderPipeline,
                    sceneCamera,
                    world,
                    masterData,
                    m_masterDataReloadCallback);
            }
            if (showAction || showLab)
            {
                m_actionStudioWindow.Draw(
                    m_isPlayMode,
                    actionLibrary,
                    m_timelineWindow,
                    renderPipeline.GetMeshLibrary(),
                    world,
                    m_selectedEntity);
            }
            if (showLab)
            {
                m_testLabWindow.Draw(
                    deltaTimeSec,
                    m_isPlayMode,
                    m_isPaused,
                    m_stepOneFrame,
                    m_isEjectCamera,
                    characterLibrary,
                    actionLibrary,
                    renderPipeline,
                    world,
                    sceneCamera,
                    decoySystem,
                    m_selectedEntity);
            }
            if (showLevel || showAction || showLab)
            {
                auto navCachePath = m_defaultScenePath;
                navCachePath.replace_extension(".navmesh");

                m_profilerWindow.DrawProfiler(
                    smoothedFPS,
                    deltaTimeSec,
                    graphicsDevice,
                    renderPipeline,
                    sceneCamera,
                    world);

                m_dataDiagnosticsWindow.Draw(
                    characterLibrary,
                    actionLibrary,
                    renderPipeline.GetMeshLibrary(),
                    m_masterDataReloadCallback);

                m_profilerWindow.DrawConsole(
                    [&world, &renderPipeline, navCachePath]()
                    {
                        auto& nav = Engine::AI::NavigationSystem::Instance();
                        nav.SetDebugDrawNavMesh(true);
                        world.UpdateTransforms();
                        nav.BakeAsync(world, renderPipeline.GetMeshLibrary(), [navCachePath](bool ok)
                        {
                            if (ok) Engine::AI::NavigationSystem::Instance().SaveNavMesh(navCachePath);
                        });
                    },
                    [this, &characterLibrary, &actionLibrary, &renderPipeline]()
                    {
                        m_dataDiagnosticsWindow.ValidateAll(characterLibrary, actionLibrary, renderPipeline.GetMeshLibrary());
                    });

                m_navigationWindow.Draw(world, renderPipeline, navCachePath);
                m_stateTreeEditorWindow.Draw(world, m_selectedEntity, enemyAISystem);
                m_playerControlsWindow.Draw(playerControls, inputManager, player, world);
            }
        }

        m_vfxEditorWindow.DrawAndUpdate(
            deltaTimeSec,
            showVFX,
            characterLibrary,
            world,
            sceneCamera,
            renderPipeline.GetParticlePass(),
            renderPipeline.GetTrailPass());
        if (rebuiltLayoutThisFrame)
        {
            if (showVFX) ImGui::SetWindowFocus(WinId::VFXInspector);
            else if (showLevel) ImGui::SetWindowFocus(WinId::AssetBrowser);
            else if (showAction || showLab) ImGui::SetWindowFocus(WinId::Timeline);
        }

        m_timelineWindow.DrawAndSync(
            deltaTimeSec,
            m_isPlayMode,
            showAction || showLab,
            m_selectedEntity,
            world,
            actionLibrary,
            renderPipeline.GetMeshLibrary(),
            renderPipeline.GetParticlePass(),
            renderPipeline.GetDebugPass(),
            audioManager);

#if !ENGINE_RELEASE
        if (showEditorPanels && m_showImGuiDemo)
        {
            ImGui::ShowDemoWindow(&m_showImGuiDemo);
        }
#endif
    }

    void EditorApplication::BuildWorkspaceDockLayout(unsigned int dockspaceId, float width, float height)
    {
        const ImGuiID rootId = static_cast<ImGuiID>(dockspaceId);
        ImGui::DockBuilderRemoveNode(rootId);
        const ImGuiDockNodeFlags dockFlags =
            static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_DockSpace) |
            static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_PassthruCentralNode);
        ImGui::DockBuilderAddNode(rootId, dockFlags);
        ImGui::DockBuilderSetNodeSize(rootId, ImVec2(width, height));

        ImGuiID centerId = rootId;
        ImGuiID leftId = 0;
        ImGuiID rightId = 0;
        ImGuiID bottomId = 0;

        switch (m_workspace)
        {
        case EditorWorkspace::LevelDesign:
        {
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.20f, &leftId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.27f, &rightId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.30f, &bottomId, &centerId);

            ImGui::DockBuilderDockWindow(WinId::Hierarchy, leftId);
            ImGui::DockBuilderDockWindow(WinId::Inspector, rightId);

            // Bottom 5-tab professional dock (matching FrameworkDx12 order!)
            ImGui::DockBuilderDockWindow(WinId::AssetBrowser, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Profiler, bottomId);
            ImGui::DockBuilderDockWindow(WinId::DataDiagnostics, bottomId);
            ImGui::DockBuilderDockWindow(WinId::OutputLog, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Navigation, bottomId);
            ImGui::DockBuilderDockWindow(WinId::StateTree, bottomId);
            ImGui::DockBuilderDockWindow(WinId::PlayerControls, bottomId);
            break;
        }
        case EditorWorkspace::ActionStudio:
        {
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.23f, &leftId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.29f, &rightId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.30f, &bottomId, &centerId);

            // Tab ActionStudio + Hierarchy cleanly on the left (ActionStudio active by default)
            ImGui::DockBuilderDockWindow(WinId::Hierarchy, leftId);
            ImGui::DockBuilderDockWindow(WinId::ActionStudio, leftId);
            ImGui::DockBuilderDockWindow(WinId::Inspector, rightId);
            ImGui::DockBuilderDockWindow(WinId::Timeline, bottomId);
            ImGui::DockBuilderDockWindow(WinId::StateTree, bottomId);
            ImGui::DockBuilderDockWindow(WinId::PlayerControls, bottomId);
            ImGui::DockBuilderDockWindow(WinId::AssetBrowser, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Profiler, bottomId);
            ImGui::DockBuilderDockWindow(WinId::DataDiagnostics, bottomId);
            ImGui::DockBuilderDockWindow(WinId::OutputLog, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Navigation, bottomId);
            break;
        }
        case EditorWorkspace::TestLab:
        {
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.23f, &leftId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.28f, &rightId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.28f, &bottomId, &centerId);

            ImGui::DockBuilderDockWindow(WinId::Hierarchy, leftId);
            ImGui::DockBuilderDockWindow(WinId::TestLab, leftId);
            ImGui::DockBuilderDockWindow(WinId::ActionStudio, rightId);
            ImGui::DockBuilderDockWindow(WinId::Inspector, rightId);
            ImGui::DockBuilderDockWindow(WinId::Timeline, bottomId);
            ImGui::DockBuilderDockWindow(WinId::StateTree, bottomId);
            ImGui::DockBuilderDockWindow(WinId::PlayerControls, bottomId);
            ImGui::DockBuilderDockWindow(WinId::AssetBrowser, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Profiler, bottomId);
            ImGui::DockBuilderDockWindow(WinId::DataDiagnostics, bottomId);
            ImGui::DockBuilderDockWindow(WinId::OutputLog, bottomId);
            ImGui::DockBuilderDockWindow(WinId::Navigation, bottomId);
            break;
        }
        case EditorWorkspace::VFXLab:
        {
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.21f, &leftId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.31f, &rightId, &centerId);
            ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.28f, &bottomId, &centerId);

            ImGui::DockBuilderDockWindow(WinId::VFXEditor, leftId);
            ImGui::DockBuilderDockWindow(WinId::Inspector, rightId);
            ImGui::DockBuilderDockWindow(WinId::VFXInspector, rightId);
            ImGui::DockBuilderDockWindow(WinId::VFXTimeline, bottomId);
            break;
        }
        }

        ImGui::DockBuilderFinish(rootId);
    }

    void EditorApplication::DrawBottomStatusBar(
        float smoothedFPS,
        Engine::Rendering::RenderPipeline& renderPipeline,
        const Engine::Scene::World& world)
    {
        constexpr float kStatusBarHeight = 25.0f;
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x, vp->WorkPos.y + vp->WorkSize.y - kStatusBarHeight));
        ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x, kStatusBarHeight));
        ImGui::SetNextWindowViewport(vp->ID);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoSavedSettings;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 3.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.072f, 0.084f, 0.110f, 0.98f));

        if (ImGui::Begin("##BottomStatusBar", nullptr, flags))
        {
            const auto logs = System::Core::Logger::Get().GetHistorySnapshot();
            if (!logs.empty())
            {
                const auto& last = logs.back();
                ImGui::TextColored(ImVec4(0.62f, 0.72f, 0.86f, 1.0f), "ログ [%s] %s", last.Category.c_str(), last.Message.c_str());
            }
            else
            {
                ImGui::TextDisabled("準備完了 | 右ドラッグ+WASD: カメラ移動 | 1/2/3: 移動/回転/拡縮");
            }

            const auto& stats = renderPipeline.GetLastFrameStats();
            const auto* sel = world.FindEntity(m_selectedEntity);
            char rightBuf[256]{};
            std::snprintf(
                rightBuf, sizeof(rightBuf),
                "%s | 選択: %s | %.0f FPS | Draws: %u | VFX: %u",
                WorkspaceDisplayName(m_workspace),
                sel ? sel->Name.c_str() : "なし",
                smoothedFPS,
                stats.DrawCalls,
                renderPipeline.GetParticlePass().GetActiveParticleCount());

            const float textW = ImGui::CalcTextSize(rightBuf).x;
            const float btnW = 118.0f;
            const float rightStart = std::max(ImGui::GetCursorPosX() + 16.0f, ImGui::GetWindowWidth() - textW - btnW - 24.0f);
            ImGui::SameLine(rightStart);
            ImGui::TextColored(ImVec4(0.50f, 0.92f, 0.65f, 1.0f), "%s", rightBuf);
            ImGui::SameLine();
            if (ImGui::SmallButton("レイアウト初期化"))
            {
                m_layoutNeedsRebuild = true;
            }
        }
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

    void EditorApplication::DrawMainMenuBar(
        float smoothedFPS,
        System::RHI::GraphicsDevice& graphicsDevice,
        Engine::Rendering::RenderPipeline& renderPipeline,
        Engine::Rendering::SceneCamera& sceneCamera,
        Engine::Scene::World& world,
        const Engine::Serialization::MasterDataManager& masterData,
        Game::PlayerBase& player)
    {
        if (!ImGui::BeginMainMenuBar())
        {
            return;
        }

        if (!m_isPlayMode || m_showEditorOverlayInPlay)
        {
            if (ImGui::BeginMenu("ファイル"))
            {
                if (ImGui::MenuItem("シーンを保存", "Ctrl+S", false, !m_isPlayMode))
                {
                    Engine::Serialization::SceneSerializer::SaveScene(m_defaultScenePath, world, sceneCamera);
                }
                if (ImGui::MenuItem("シーンを読込", "Ctrl+O", false, !m_isPlayMode))
                {
                    if (Engine::Serialization::SceneSerializer::LoadScene(m_defaultScenePath, world, sceneCamera))
                    {
                        m_selectedEntity = {};
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("マスターデータJSONを再読込") && m_masterDataReloadCallback)
                {
                    m_masterDataReloadCallback();
                }
                ImGui::MenuItem("EXステージ強制解放プレビュー (TitleにEX GAME表示)", nullptr, &m_debugForceExUnlock);
                ImGui::MenuItem("Tabでエディタを開いたら自動一時停止", nullptr, &m_autoPauseOnOverlayOpen);
                ImGui::Separator();
                if (ImGui::MenuItem("終了"))
                {
                    ::PostQuitMessage(0);
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("エンティティ", !m_isPlayMode))
            {
                auto spawnPrimitive = [&](const char* baseName, const char* meshKey)
                {
                    const auto id = world.CreateEntity(std::string(baseName) + "_" + std::to_string(world.GetEntities().size()));
                    if (auto* rec = world.FindEntity(id))
                    {
                        rec->MeshRenderer.Enabled = true;
                        rec->MeshRenderer.MeshAssetPath = meshKey;
                        rec->Transform.Dirty = true;
                    }
                    world.UpdateTransforms();
                    m_selectedEntity = id;
                };

                if (ImGui::MenuItem("キューブを追加"))     spawnPrimitive("Cube", "Primitive:Cube");
                if (ImGui::MenuItem("球体を追加"))         spawnPrimitive("Sphere", "Primitive:Sphere");
                if (ImGui::MenuItem("カプセルを追加"))     spawnPrimitive("Capsule", "Primitive:Capsule");
                if (ImGui::MenuItem("床プレーンを追加"))   spawnPrimitive("Plane", "Primitive:Plane");
                if (ImGui::MenuItem("人型モデルを追加"))   spawnPrimitive("Humanoid", "Primitive:Humanoid");
                if (ImGui::MenuItem("敵ウォリアーを追加"))
                {
                    const auto id = world.CreateEntity("Enemy_Warrior_" + std::to_string(world.GetEntities().size()));
                    if (auto* rec = world.FindEntity(id))
                    {
                        rec->Transform.Position = { 0.0f, 0.0f, 4.0f };
                        rec->Transform.RotationEuler = { 0.0f, DirectX::XMConvertToRadians(180.0f), 0.0f };
                        rec->Transform.Dirty = true;
                        rec->MeshRenderer.Enabled = true;
                        rec->MeshRenderer.MeshAssetPath = "Primitive:EnemyHumanoid";
                        rec->Animator.Enabled = true;
                        rec->Animator.ActiveClipName = "Player_Idle";
                        rec->Combat.Enabled = true;
                        rec->Combat.Team = Engine::Scene::CombatTeam::Enemy;
                        rec->Combat.MaxHP = masterData.GetEnemyWarriorData().MaxHP;
                        rec->Combat.CurrentHP = rec->Combat.MaxHP;
                        rec->Combat.BaseAttackPower = masterData.GetEnemyWarriorData().BaseAttackPower;
                        rec->EnemyAI.Enabled = true;
                        rec->EnemyAI.CanAttack = true;
                    }
                    world.UpdateTransforms();
                    m_selectedEntity = id;
                }
                ImGui::Separator();
                if (ImGui::MenuItem("空のエンティティを追加"))
                {
                    m_selectedEntity = world.CreateEntity("Entity_" + std::to_string(world.GetEntities().size()));
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("表示"))
            {
                bool showGrid = renderPipeline.IsGridVisible();
                if (ImGui::MenuItem("無限XZグリッド", nullptr, &showGrid))
                {
                    renderPipeline.SetShowGrid(showGrid);
                }
                bool showBones = renderPipeline.AreBonesVisible();
                if (ImGui::MenuItem("ボーン(骨格)を表示", nullptr, &showBones))
                {
                    renderPipeline.SetShowBones(showBones);
                }
                bool showNav = Engine::AI::NavigationSystem::Instance().IsDebugDrawNavMeshEnabled();
                if (ImGui::MenuItem("ナビメッシュを表示 (NavMesh)", nullptr, &showNav))
                {
                    Engine::AI::NavigationSystem::Instance().SetDebugDrawNavMesh(showNav);
                }
                bool volumeFill = renderPipeline.GetDebugPass().IsVolumeFillEnabled();
                if (ImGui::MenuItem("判定ボリューム半透明塗りつぶし", nullptr, &volumeFill))
                {
                    renderPipeline.GetDebugPass().SetVolumeFillEnabled(volumeFill);
                }
                bool shadows = renderPipeline.AreShadowsEnabled();
                if (ImGui::MenuItem("リアルタイム影 (PCF)", nullptr, &shadows))
                {
                    renderPipeline.SetShadowsEnabled(shadows);
                }
                bool bloom = renderPipeline.GetPostProcess().GetSettings().BloomEnabled;
                if (ImGui::MenuItem("HDRブルーム発光", nullptr, &bloom))
                {
                    renderPipeline.GetPostProcess().GetSettings().BloomEnabled = bloom;
                }
                if (ImGui::MenuItem("シーンカメラをリセット", nullptr, false, !m_isPlayMode))
                {
                    sceneCamera.LookAt({ 0.0f, 5.2f, -13.5f }, { 0.0f, 1.4f, 0.0f });
                    sceneCamera.MoveSpeed = 9.0f;
                }
                ImGui::Separator();
                if (ImGui::MenuItem("ウィンドウ配置を初期化"))
                {
                    m_layoutNeedsRebuild = true;
                }
                ImGui::MenuItem("ImGui デモウィンドウ", nullptr, &m_showImGuiDemo);
                ImGui::EndMenu();
            }
            ImGui::Separator();

            // 1-Click Numbered Workspace Tabs (auto-docks panels cleanly!)
            auto drawWsBtn = [&](const char* label, EditorWorkspace ws)
            {
                const bool active = (m_workspace == ws);
                if (active)
                {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
                }
                if (ImGui::SmallButton(label))
                {
                    if (m_workspace != ws)
                    {
                        m_workspace = ws;
                        m_layoutNeedsRebuild = true;
                    }
                }
                if (active) ImGui::PopStyleColor();
                ImGui::SameLine(0, 4.0f);
            };
            drawWsBtn("1.ステージ制作", EditorWorkspace::LevelDesign);
            drawWsBtn("2.アクション・戦闘", EditorWorkspace::ActionStudio);
            drawWsBtn("3.実験室", EditorWorkspace::TestLab);
            drawWsBtn("4.VFX・見た目", EditorWorkspace::VFXLab);
            ImGui::Separator();
        }

        if (!m_isPlayMode)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.72f, 0.35f, 1.0f));
            if (ImGui::SmallButton(" ▶ ゲーム再生 (Tab) "))
            {
                m_isPlayMode = true;
                m_isPaused = false;
                m_pausedByAutoOverlay = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = false;
                if (m_playModeCallback) m_playModeCallback(true, false);
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine();
            const auto* selEnt = m_selectedEntity.IsValid() ? world.FindEntity(m_selectedEntity) : nullptr;
            const bool canTestEnemy = (selEnt != nullptr && selEnt->EnemyAI.Enabled);
            ImGui::BeginDisabled(!canTestEnemy);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.44f, 0.12f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.92f, 0.56f, 0.18f, 1.0f));
            if (ImGui::SmallButton(" この敵を実行 ") && canTestEnemy)
            {
                m_isPlayMode = true;
                m_isPaused = false;
                m_pausedByAutoOverlay = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = true;
                m_layoutNeedsRebuild = true;
                if (m_testSelectedEnemyCallback) m_testSelectedEnemyCallback(m_selectedEntity);
                ImGui::SetWindowFocus(WinId::StateTree);
            }
            ImGui::PopStyleColor(2);
            ImGui::EndDisabled();
            if (!canTestEnemy && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::SetTooltip("ヒエラルキーまたはビューポートで敵エンティティを選択すると単体テスト実行できます");
            }

            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.44f, 0.72f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.58f, 0.88f, 1.0f));
            if (ImGui::SmallButton(" タイトル再生 "))
            {
                m_isPlayMode = true;
                m_isPaused = false;
                m_pausedByAutoOverlay = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = false;
                if (m_playModeCallback) m_playModeCallback(true, true);
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine();
            ImGui::Separator();

            // Quick Editor Viewport Debug Toggles
            auto drawTogglePill = [&](const char* label, bool active) -> bool
            {
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.48f, 0.52f, 1.0f));
                const bool clicked = ImGui::SmallButton(label);
                if (active) ImGui::PopStyleColor();
                ImGui::SameLine(0.0f, 3.0f);
                return clicked;
            };
            if (drawTogglePill("グリッド", renderPipeline.IsGridVisible()))
            {
                renderPipeline.SetShowGrid(!renderPipeline.IsGridVisible());
            }
            if (drawTogglePill("ボーン", renderPipeline.AreBonesVisible()))
            {
                renderPipeline.SetShowBones(!renderPipeline.AreBonesVisible());
            }
            if (drawTogglePill("判定塗り", renderPipeline.GetDebugPass().IsVolumeFillEnabled()))
            {
                renderPipeline.GetDebugPass().SetVolumeFillEnabled(!renderPipeline.GetDebugPass().IsVolumeFillEnabled());
            }
            if (ImGui::SmallButton("JSON再読込(F8)") && m_masterDataReloadCallback)
            {
                m_masterDataReloadCallback();
            }
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.72f, 0.35f, 1.0f));
            if (ImGui::SmallButton(" ▶ ゲームへ戻る (Tab) "))
            {
                ToggleEditorOverlayInPlay();
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.22f, 0.22f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.30f, 0.30f, 1.0f));
            if (ImGui::SmallButton(" ■ 編集モード "))
            {
                m_isPlayMode = false;
                m_isPaused = false;
                m_pausedByAutoOverlay = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = true;
                m_layoutNeedsRebuild = true;
                if (m_playModeCallback) m_playModeCallback(false, false);
            }
            ImGui::PopStyleColor(2);

            ImGui::SameLine();
            if (ImGui::SmallButton(m_isPaused ? "再開(F5)" : "停止(F5)"))
            {
                m_isPaused = !m_isPaused;
                m_pausedByAutoOverlay = false;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("+1F(F6)"))
            {
                m_isPaused = true;
                m_pausedByAutoOverlay = false;
                m_stepOneFrame = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(m_isEjectCamera ? "TPS(F7)" : "自由視点(F7)"))
            {
                m_isEjectCamera = !m_isEjectCamera;
            }
            ImGui::SameLine();
            ImGui::Separator();

            // Live In-Game Debug Pills
            auto drawDebugPill = [&](const char* label, bool active) -> bool
            {
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.58f, 1.0f));
                const bool clicked = ImGui::SmallButton(label);
                if (active) ImGui::PopStyleColor();
                ImGui::SameLine(0.0f, 3.0f);
                return clicked;
            };
            if (drawDebugPill("判定", m_showLiveHitBoxes))
            {
                m_showLiveHitBoxes = !m_showLiveHitBoxes;
            }
            if (drawDebugPill("無敵", m_debugGodMode))
            {
                m_debugGodMode = !m_debugGodMode;
            }
            char speedBuf[24]{};
            std::snprintf(speedBuf, sizeof(speedBuf), "速度:%.2gx", m_debugTimeScale);
            if (drawDebugPill(speedBuf, m_debugTimeScale < 0.99f))
            {
                if (m_debugTimeScale > 0.75f)      m_debugTimeScale = 0.5f;
                else if (m_debugTimeScale > 0.35f) m_debugTimeScale = 0.25f;
                else                               m_debugTimeScale = 1.0f;
            }
            if (ImGui::SmallButton("必殺MAX"))
            {
                player.ForceFillUlt();
                ENGINE_LOG_INFO("Debug", "Player Ultimate Gauge filled to 100%.");
            }
            ImGui::SameLine(0.0f, 3.0f);
            if (ImGui::SmallButton("全回復"))
            {
                for (auto& ent : world.GetEntities())
                {
                    if (ent.Combat.Enabled && ent.Combat.Team == Engine::Scene::CombatTeam::Player)
                    {
                        ent.Combat.CurrentHP = ent.Combat.MaxHP;
                        ent.Combat.CurrentStamina = ent.Combat.MaxStamina;
                        ent.Combat.IsDead = false;
                        break;
                    }
                }
                ENGINE_LOG_INFO("Debug", "Player HP & Stamina restored to 100%.");
            }
        }

        const auto& stats = renderPipeline.GetLastFrameStats();
        ImGui::Separator();
        if (m_isPlayMode)
        {
            ImGui::TextColored(
                ImVec4(0.38f, 0.95f, 0.52f, 1.0f),
                "[%s | Tab:開閉 | F5:停止 | F6:+1F | F7:自由視点 | F8:JSON再読込] %.1f FPS",
                m_isPaused ? "一時停止中" : "ライブ実行中",
                smoothedFPS);
        }
        else
        {
            ImGui::TextDisabled(
                "GPU: %s | %.1f FPS | Draws: %u (Inst:%u Cull:%u) | Tris: %u | HotReload: %u",
                graphicsDevice.GetAdapterName().c_str(),
                smoothedFPS,
                stats.DrawCalls,
                stats.InstancedBatches,
                stats.CulledEntities,
                stats.Triangles,
                masterData.GetHotReloadCount());
        }

        ImGui::EndMainMenuBar();
    }

    void EditorApplication::DrawViewportGizmo(
        const Engine::Rendering::SceneCamera& sceneCamera,
        Engine::Scene::World& world)
    {
        auto* selected = world.FindEntity(m_selectedEntity);
        if (!selected)
        {
            return;
        }

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        const float gx = m_hasCustomViewport ? m_viewportX : vp->Pos.x;
        const float gy = m_hasCustomViewport ? m_viewportY : vp->Pos.y;
        const float gw = m_hasCustomViewport ? m_viewportW : vp->Size.x;
        const float gh = m_hasCustomViewport ? m_viewportH : vp->Size.y;

        ImGuizmo::SetOrthographic(false);
        ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList());
        ImGuizmo::SetRect(gx, gy, gw, gh);

        const float aspect = (gh > 0.0f) ? (gw / gh) : 1.777f;
        const auto viewMat = sceneCamera.GetViewMatrix();
        const auto projMat = sceneCamera.GetProjectionMatrix(aspect);

        ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE;
        if (m_gizmoOperation == 1) op = ImGuizmo::ROTATE;
        if (m_gizmoOperation == 2) op = ImGuizmo::SCALE;

        const ImGuizmo::MODE mode = (m_gizmoMode == 0) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

        if (ImGuizmo::Manipulate(
                &viewMat.M._11,
                &projMat.M._11,
                op,
                mode,
                &selected->Transform.WorldMatrix.M._11))
        {
            float translation[3]{};
            float rotationDeg[3]{};
            float scale[3]{};
            ImGuizmo::DecomposeMatrixToComponents(
                &selected->Transform.WorldMatrix.M._11, translation, rotationDeg, scale);

            selected->Transform.Position = { translation[0], translation[1], translation[2] };
            selected->Transform.RotationEuler = {
                DirectX::XMConvertToRadians(rotationDeg[0]),
                DirectX::XMConvertToRadians(rotationDeg[1]),
                DirectX::XMConvertToRadians(rotationDeg[2])
            };
            selected->Transform.Scale = { scale[0], scale[1], scale[2] };
            selected->Transform.Dirty = true;
        }
    }
} // namespace Editor

#endif // WITH_EDITOR
