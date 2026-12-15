#include "Application/GameApplication.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include "Engine/AI/NavigationSystem.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/CrashHandler.h"
#include "System/Core/JobSystem.h"
#include "System/Core/Logger.h"
#include "System/Core/Profiler.h"
#include "Engine/Scene/SceneSerializer.h"
#include "System/Serialization/JsonCodec.h"
#include "Engine/Data/TimelineSerializer.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

namespace Game
{
    namespace
    {
        std::wstring Utf8ToWide(const std::string& utf8)
        {
            if (utf8.empty())
            {
                return {};
            }
            const int len = ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
            if (len <= 0)
            {
                return {};
            }
            std::wstring out(static_cast<std::size_t>(len), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), out.data(), len);
            return out;
        }
    } // namespace

    bool GameApplication::IsPlayModeActive() const noexcept
    {
#if WITH_EDITOR
        return m_editor.IsPlayMode();
#else
        return true;
#endif
    }

    void GameApplication::RenderSplashProgress(const BootConfig& boot, Engine::f32 progress, const char* statusText)
    {
        if (!boot.UseSplash)
        {
            return;
        }
        const char* subtitle = nullptr;
#if WITH_EDITOR
        if (m_launchOptions.BootInEditorMode)
        {
            subtitle = "DIRECTX 12 ENGINE  //  INTEGRATED EDITOR BOOT";
        }
#endif
        m_uiRuntime.RenderSplashFrame(m_graphicsDevice, progress, statusText, boot.SplashBannerPath, subtitle);
    }

    bool GameApplication::InitWindowGraphicsAndUI(
        HINSTANCE instance,
        const BootConfig& boot,
        const std::filesystem::path& logsRoot)
    {
        System::Platform::WindowDesc winDesc;
        winDesc.Title = Utf8ToWide(m_baseWindowTitle);
        winDesc.Width = boot.Width;
        winDesc.Height = boot.Height;
        winDesc.Resizable = true;
        winDesc.StartAsSplash = boot.UseSplash;
        winDesc.SplashWidth = boot.SplashWidth;
        winDesc.SplashHeight = boot.SplashHeight;

        if (!m_window.Create(instance, winDesc))
        {
            return false;
        }

        System::Core::JobSystem::Instance().Start();

        System::RHI::GraphicsDeviceDesc gfxDesc;
        gfxDesc.WindowHandle = m_window.GetHandle();
        gfxDesc.Width = m_window.GetWidth();
        gfxDesc.Height = m_window.GetHeight();
        gfxDesc.VSync = boot.VSync;
        gfxDesc.ShaderLogDirectory = logsRoot / "ShaderCompile";

        if (!m_graphicsDevice.Initialize(gfxDesc))
        {
            return false;
        }

        const bool enableDocking = (WITH_EDITOR != 0);
        if (!m_uiRuntime.Initialize(
                m_window.GetHandle(),
                m_graphicsDevice,
                enableDocking,
                logsRoot / "imgui.ini"))
        {
            return false;
        }

        const auto& uiFonts = m_uiRuntime.GetFontSet();
        GameHUDFonts hudFonts{};
        hudFonts.Small     = uiFonts.Small;
        hudFonts.Body      = uiFonts.Body;
        hudFonts.Subhead   = uiFonts.Subhead;
        hudFonts.Display   = uiFonts.Display;
        hudFonts.Large     = uiFonts.Large;
        hudFonts.Hero      = uiFonts.Hero;
        hudFonts.Telemetry = uiFonts.Telemetry;
        GameHUDRenderer::SetFonts(hudFonts);

#if WITH_EDITOR
        if (!m_editor.Initialize(
                m_graphicsDevice,
                m_defaultScenePath,
                m_timelinesDir,
                m_defaultTimelinePath))
        {
            return false;
        }
        m_editor.SetPlayModeToggleCallback([this](bool enterPlay, bool startFromTitle)
        {
            OnPlayModeToggled(enterPlay, startFromTitle);
        });
        m_editor.SetTestSelectedEnemyCallback([this](Engine::Scene::EntityId targetEnemyId)
        {
            OnTestSelectedEnemyStarted(targetEnemyId);
        });
        m_editor.SetMasterDataReloadCallback([this]()
        {
            ReloadAllRuntimeData();
        });
        m_editor.SetGameFlowActionCallback([this](GameFlowAction action)
        {
            HandleGameFlowAction(action);
        });
#endif
        return true;
    }

    bool GameApplication::InitRuntimeDataAndRenderPipeline(const BootConfig& boot)
    {
        m_configManager.LoadAll(m_projectRoot);
        m_masterData.Initialize(m_projectRoot);
        m_actionLibrary.Initialize(m_projectRoot);
        m_characterLibrary.Initialize(m_projectRoot);
        m_player.InitializeWeapons(m_projectRoot);
        m_enemyAISystem.InitializeStateTrees(m_projectRoot);
        m_battleRecord.Initialize(m_projectRoot);
        m_userConfig.Initialize(m_projectRoot);
        Game::UI::SetLanguage(m_userConfig.Data().Language);
        m_playerControls.Initialize(m_projectRoot);

        const std::string initialManifestRel = m_launchOptions.BootDirectlyToExStage
            ? std::string("Assets/Data/Stages/StageEX/StageEX.stage.json")
            : m_configManager.GetEngine().InitialStageManifest;
        const std::filesystem::path initialStageManifest = m_projectRoot / initialManifestRel;
        const bool loadedModularStage = std::filesystem::exists(initialStageManifest) &&
            m_stageDirector.LoadStage(m_projectRoot, initialStageManifest, m_characterLibrary, m_world, m_sceneCamera);
        if (loadedModularStage)
        {
            m_loadedStageManifestRel = initialManifestRel;
        }
        else if (!std::filesystem::exists(m_defaultScenePath) ||
                 !Engine::Serialization::SceneSerializer::LoadScene(m_defaultScenePath, m_world, m_sceneCamera))
        {
            PopulateDefaultScene();
            Engine::Serialization::SceneSerializer::SaveScene(m_defaultScenePath, m_world, m_sceneCamera);
        }

        if (m_stageDirector.IsStageLoaded())
        {
            m_meshPreloader.Start(m_projectRoot, m_stageDirector.CollectStageModelPaths(m_world, m_characterLibrary));
        }

        if (!m_renderPipeline.Initialize(m_graphicsDevice, m_projectRoot, m_projectRoot / "Assets" / "Shaders"))
        {
            ENGINE_LOG_ERROR("Game", "RenderPipeline initialization failed.");
            return false;
        }

        RenderSplashProgress(boot, 0.76f, "サウンド・設定復元・GPUバッチ転送中...");
        m_audio.Initialize(m_projectRoot);
        ApplyAllConfigs();
        m_userConfig.ApplyToSystems(
            m_audio,
            m_renderPipeline.GetPostProcess(),
            m_window,
            m_player.GetGameCamera(),
            false);
        m_playerControls.ApplyToInput(m_input);
        m_player.ApplyPlayerControls(m_playerControls.Data());

        m_window.SetResizeCallback([this](Engine::u32 newWidth, Engine::u32 newHeight)
        {
            m_graphicsDevice.Resize(newWidth, newHeight);
            m_renderPipeline.OnResize(m_graphicsDevice, newWidth, newHeight);
        });

        if (!std::filesystem::exists(m_defaultTimelinePath) ||
            !Engine::Serialization::TimelineSerializer::LoadTimeline(m_defaultTimelinePath, m_runtimeSlashTimeline))
        {
            m_runtimeSlashTimeline = Engine::Animation::ProceduralAnimationLibrary::CreateDefaultSlashTimeline();
        }

        m_input.Initialize(m_window.GetHandle());
        m_window.SetMessageHook([this](HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& outResult)
        {
            if (m_input.ProcessMessage(msg, wParam, lParam, outResult))
            {
                return true;
            }
            if (m_uiRuntime.HandleWin32Message(hwnd, msg, wParam, lParam, outResult))
            {
                return true;
            }
            return false;
        });

        if (auto* player = CharacterBase::FindPlayer(m_world, m_configManager.GetEngine().PlayerEntityName))
        {
            player->Animator.Enabled = true;
            if (!player->Combat.Enabled)
            {
                player->Combat.Enabled = true;
                player->Combat.Team = Engine::Scene::CombatTeam::Player;
            }
        }

        ApplyMasterDataToWorld();
        m_combatSystem.Reset(m_world);
        m_enemyAISystem.Reset(m_world);
        Engine::AI::NavigationSystem::Instance().Initialize();
        return true;
    }

    void GameApplication::RunSplashPreloadLoop(
        const BootConfig& boot,
        std::chrono::high_resolution_clock::time_point preloadStartTime)
    {
        if (!boot.UseSplash)
        {
            (void)preloadStartTime;
            return;
        }

        while (m_meshPreloader.IsRunning())
        {
            if (!m_window.PumpMessages())
            {
                break;
            }
            m_meshPreloader.PumpGPUUploads(m_renderPipeline.GetMeshLibrary(), m_graphicsDevice, 16u);
            const Engine::u32 done = m_meshPreloader.GetUploadedCount();
            const Engine::u32 total = std::max<Engine::u32>(1u, m_meshPreloader.GetTotalCount());
            const Engine::f32 p = 0.86f + 0.13f * m_meshPreloader.GetProgress();
            char statusBuf[160]{};
            std::snprintf(statusBuf, sizeof(statusBuf), "ゲームアセット並列プリロード中 (%u/%u)...", done, total);
            RenderSplashProgress(boot, p, statusBuf);
            if (m_meshPreloader.IsRunning())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
        }

        const auto preloadEndTime = std::chrono::high_resolution_clock::now();
        const double preloadMs = std::chrono::duration<double, std::milli>(preloadEndTime - preloadStartTime).count();
        ENGINE_LOG_INFO(
            "MeshPreloader",
            "Parallel preload finished during Splash in " +
            std::to_string(static_cast<int>(preloadMs)) + " ms (" +
            std::to_string(m_meshPreloader.GetTotalCount()) + " meshes).");

        RenderSplashProgress(boot, 1.00f, "起動完了！");
        if (boot.SplashCompleteDelayMs > 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(boot.SplashCompleteDelayMs));
        }
        m_window.SetNormalWindowMode(boot.Width, boot.Height);
    }

    void GameApplication::FinalizeBootModeAndNavMesh()
    {
        if (m_launchOptions.MaxFrames == 0 && m_userConfig.Data().Fullscreen && !m_launchOptions.BootInEditorMode)
        {
            m_window.SetFullscreen(true);
        }

        m_stageSnapshotWorld = m_world;
        m_stageSnapshotCamera = m_sceneCamera;
        m_hasStageSnapshot = true;

#if WITH_EDITOR
        if (m_launchOptions.BootInEditorMode)
        {
            m_renderPipeline.SetShowGrid(true);
            m_renderPipeline.SetShowBones(true);
            m_renderPipeline.SetTitleCoreMode(false);
            m_editor.SetPlayModeState(/*isPlayMode=*/false, /*showEditorOverlay=*/true);
            m_audio.StopBGM();
            ENGINE_LOG_INFO("GameFlow", "Booted directly into Integrated Editor Mode (--editor). Press Tab to Play.");
        }
        else
#endif
        {
            m_renderPipeline.SetShowGrid(false);
            m_renderPipeline.SetShowBones(false);
#if WITH_EDITOR
            m_editor.SetPlayModeState(/*isPlayMode=*/true, /*showEditorOverlay=*/false);
#endif
            if (m_launchOptions.BootDirectlyToExStage)
            {
                BeginGameSession();
                ENGINE_LOG_INFO("GameFlow", "Booted directly into EX Stage (--ex-smoke-test).");
            }
            else
            {
                m_gameFlowSystem.ResetToTitle(m_sceneCamera);
                m_audio.PlayBGM("title_ambient", 0.35f);
                ENGINE_LOG_INFO("GameFlow", "Booted cleanly at Title Screen (press Tab anytime to toggle Editor).");
            }
        }

        m_timer.Reset();
        if (m_launchOptions.MaxFrames == 0)
        {
            std::filesystem::path navCachePath = m_defaultScenePath;
            navCachePath.replace_extension(".navmesh");
            auto& nav = Engine::AI::NavigationSystem::Instance();
            if (!std::filesystem::exists(navCachePath) || !nav.LoadNavMesh(navCachePath))
            {
                m_world.UpdateTransforms();
                nav.BakeAsync(m_world, m_renderPipeline.GetMeshLibrary(), [navCachePath](bool ok)
                {
                    if (ok)
                    {
                        Engine::AI::NavigationSystem::Instance().SaveNavMesh(navCachePath);
                    }
                });
            }
        }
    }

    bool GameApplication::Initialize(HINSTANCE instance, const LaunchOptions& options)
    {
        m_launchOptions = options;
        m_isExStageSelected = options.BootDirectlyToExStage;
        m_projectRoot = ResolveProjectRoot();

        const std::filesystem::path arenaScenePath = m_projectRoot / "Assets" / "Data" / "Scenes" / "ArenaStage.json";
        const std::filesystem::path defaultScenePath = m_projectRoot / "Assets" / "Data" / "Scenes" / "DefaultScene.json";
        m_defaultScenePath = std::filesystem::exists(arenaScenePath) ? arenaScenePath : defaultScenePath;
        m_timelinesDir = m_projectRoot / "Assets" / "Data" / "Timelines";
        m_defaultTimelinePath = m_timelinesDir / "tl_player_slash_01.json";

        const std::filesystem::path logsRoot = m_projectRoot / "UserData" / "Logs";
        System::Core::CrashHandler::Install(logsRoot / "CrashDumps");
        System::Core::Logger::Get().Initialize(logsRoot / "Runtime");

        ENGINE_LOG_INFO(
            "Game",
            std::string("Starting Game.exe [") + System::Core::GetBuildConfigurationName() +
            (WITH_EDITOR ? " | Integrated Editor: Tab]" : " | Shipping]"));
        ENGINE_LOG_INFO("Game", "Project Root: " + m_projectRoot.string());

        System::Serialization::JsonDocument configDoc;
        configDoc.LoadFromFile(m_projectRoot / "Assets" / "Data" / "Config" / "EngineConfig.json");

        m_baseWindowTitle = configDoc.GetString("windowTitle", "EIDOLON // SEVER - DirectX 12");
#if WITH_EDITOR
        m_baseWindowTitle += std::string(" [") + System::Core::GetBuildConfigurationName() + " | Tab: Editor]";
#endif

        BootConfig boot{};
        boot.Width = configDoc.GetUInt("windowWidth", 1920);
        boot.Height = configDoc.GetUInt("windowHeight", 1080);
        boot.VSync = configDoc.GetBool("vsync", true);
        boot.UseSplash = configDoc.GetBool("showSplashScreen", true) && (m_launchOptions.MaxFrames == 0);
        boot.SplashWidth = configDoc.GetUInt("splashWidth", 720);
        boot.SplashHeight = configDoc.GetUInt("splashHeight", 500);
        boot.SplashCompleteDelayMs = configDoc.GetUInt("splashCompleteDelayMs", 220);
        boot.SplashBannerPath = m_projectRoot / configDoc.GetString("splashBannerPath", "Assets/Art/UI/splash_keyvisual.jpg");

        if (!InitWindowGraphicsAndUI(instance, boot, logsRoot))
        {
            return false;
        }

        RenderSplashProgress(boot, 0.15f, "DirectX 12 グラフィックス初期化完了");
        RenderSplashProgress(boot, 0.44f, "統合パイプライン & Stage1 アセット並列構築中...");

        const auto preloadStartTime = std::chrono::high_resolution_clock::now();
        if (!InitRuntimeDataAndRenderPipeline(boot))
        {
            return false;
        }

        RunSplashPreloadLoop(boot, preloadStartTime);
        FinalizeBootModeAndNavMesh();

        m_initialized = true;
        return true;
    }

    void GameApplication::HandleGlobalHotkeys(bool isPlayMode)
    {
        if (m_input.IsActionTriggered("HotReload", VK_F8))
        {
            ReloadAllRuntimeData();
            ENGINE_LOG_INFO("Config", "[F8 Hot-Reload] Reloaded all JSON configs & multi-layer VFX!");
        }

        if (m_input.IsActionTriggered("Pause", VK_ESCAPE))
        {
#if WITH_EDITOR
            // If the In-Game Editor overlay is open, Esc closes the overlay cleanly if no modal is open
            if (isPlayMode && m_editor.IsEditorOverlayVisible() && !m_isSettingsMenuOpen && !m_isPauseMenuOpen)
            {
                m_editor.ToggleEditorOverlayInPlay();
                return;
            }
#endif
            if (m_isSettingsMenuOpen)
            {
                m_isSettingsMenuOpen = false;
                m_userConfig.CaptureFromSystems(m_audio, m_renderPipeline.GetPostProcess(), m_window, m_player.GetGameCamera());
                m_userConfig.Save();
                m_playerControls.ApplyToInput(m_input);
                m_player.ApplyPlayerControls(m_playerControls.Data());
                m_playerControls.Save();
                m_audio.PlayCue("PauseClose");
            }
            else if (isPlayMode && m_gameFlowSystem.IsPlaying())
            {
                m_isPauseMenuOpen = !m_isPauseMenuOpen;
                m_audio.PlayCue(m_isPauseMenuOpen ? "PauseOpen" : "PauseClose");
            }
        }
    }

    void GameApplication::UpdatePlayCursorLock(bool isPaused, bool ejectCam)
    {
        bool editorOverlayOpen = false;
#if WITH_EDITOR
        editorOverlayOpen = m_editor.IsEditorOverlayVisible();
#endif
        const bool shouldLockCursor =
            (m_launchOptions.MaxFrames == 0) &&
            m_gameFlowSystem.IsPlaying() &&
            !isPaused &&
            !ejectCam &&
            !editorOverlayOpen &&
            !m_input.IsKeyDown(VK_MENU);

        m_input.SetCursorLockMode(shouldLockCursor
            ? System::Platform::CursorLockMode::Locked
            : System::Platform::CursorLockMode::Unlocked);
    }

    int GameApplication::Run()
    {
        if (!m_initialized)
        {
            return -1;
        }

        while (m_window.PumpMessages())
        {
            if (m_window.IsMinimized())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }

            System::Core::Profiler::Get().BeginFrame();
            m_renderPipeline.GetDebugPass().BeginFrame();
            m_renderPipeline.GetHexBarrierPass().ClearFrame();
            m_renderPipeline.GetHoloRingPass().ClearFrame();
            m_renderPipeline.GetParticleFormationPass().ClearFrame();
            m_enemyAISystem.BindVfxPasses(m_renderPipeline.GetVFXPasses());
            m_timer.Tick();
            const Engine::f32 dt = m_timer.GetDeltaTime();

            if (m_meshPreloader.IsRunning())
            {
                m_meshPreloader.PumpGPUUploads(
                    m_renderPipeline.GetMeshLibrary(),
                    m_graphicsDevice,
                    m_choreography.IsTitleWarping() ? 16u : 4u);
            }

            if (m_masterData.PollHotReload(dt))
            {
                ApplyMasterDataToWorld();
            }

            {
                ENGINE_PROFILE_SCOPE("Game::Update");
                m_input.Update(m_window.GetHandle());
                m_audio.SetListener(m_sceneCamera.Position, m_sceneCamera.GetForward(), { 0.0f, 1.0f, 0.0f });
                const bool isSlowMo = (m_player.GetJustDodgeTimeScale() < 0.95f) || (m_combatSystem.GetKillSlowTimeScale() < 0.95f);
                const bool shouldDuckBgm = m_isPauseMenuOpen || m_isSettingsMenuOpen || m_player.IsUltActive() || isSlowMo;
                m_audio.SetBgmDucking(shouldDuckBgm);
                m_audio.SetSlowMotionAudio(isSlowMo);
                m_audio.Update(dt);

#if WITH_EDITOR
                m_editor.UpdateCameraInput(m_input, dt, m_sceneCamera);
                const bool isPlayMode = m_editor.IsPlayMode();
                const auto& activeTimeline = m_editor.GetActiveTimeline();
#else
                const bool isPlayMode = true;
                const auto& activeTimeline = m_runtimeSlashTimeline;
#endif
                HandleGlobalHotkeys(isPlayMode);

                Engine::f32 simDt = dt;
                if (isPlayMode)
                {
                    simDt = UpdatePlayModeSimulation(dt, activeTimeline);
                }
                else
                {
                    m_input.SetCursorLockMode(System::Platform::CursorLockMode::Unlocked);
                    EvaluateIdleAnimators(dt, true, false);
                }

                const bool isInTitleMode = isPlayMode && (m_gameFlowSystem.GetState() == GameFlowState::Title);
                if (isInTitleMode)
                {
                    m_choreography.UpdateTitleCorePass(
                        dt,
                        static_cast<Engine::f32>(m_timer.GetTotalTime()),
                        m_gameFlowSystem.GetStateTimer(),
                        m_isSettingsMenuOpen,
                        m_isExStageSelected,
                        m_input.GetMouseX(),
                        m_input.GetMouseY(),
                        m_window.GetWidth(),
                        m_window.GetHeight(),
                        m_configManager.GetVisualTheme(),
                        m_configManager.GetGameFlow(),
                        m_renderPipeline);
                }
                else
                {
                    UpdateWorldVFXAndBarriers(dt, simDt, isPlayMode);
                }
            }

            const bool isPlayModeForUI = IsPlayModeActive();
            PlayHUDContext hudCtx = BuildPlayHUDContext(isPlayModeForUI);
            DrawUIFrame(dt, isPlayModeForUI, hudCtx);

            if (Engine::AI::NavigationSystem::Instance().IsDebugDrawNavMeshEnabled())
            {
                Engine::AI::NavigationSystem::Instance().DebugDraw(m_renderPipeline.GetDebugPass(), true, true);
            }

            m_renderPipeline.RenderFrame(
                m_graphicsDevice,
                m_world,
                m_sceneCamera,
                static_cast<Engine::f32>(m_timer.GetTotalTime()),
                [this](ID3D12GraphicsCommandList* cmdList)
                {
                    m_uiRuntime.RenderDrawData(cmdList);
                });

            System::Core::Profiler::Get().EndFrame(dt * 1000.0f);

            if (m_launchOptions.MaxFrames > 0 && m_timer.GetFrameCount() >= m_launchOptions.MaxFrames)
            {
                ENGINE_LOG_INFO("Game", "Smoke test completed (" + std::to_string(m_timer.GetFrameCount()) + " frames).");
                ::PostQuitMessage(0);
            }
        }

        return 0;
    }

    void GameApplication::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        ENGINE_LOG_INFO("Game", "Shutting down Game.exe...");
        Engine::AI::NavigationSystem::Instance().Shutdown();
        m_meshPreloader.Stop();
        System::Core::JobSystem::Instance().Stop();
        m_userConfig.CaptureFromSystems(m_audio, m_renderPipeline.GetPostProcess(), m_window, m_player.GetGameCamera());
        m_userConfig.Save();
        m_graphicsDevice.WaitForGPU();

#if WITH_EDITOR
        m_editor.Shutdown();
#endif
        GameHUDRenderer::SetFonts({});
        m_uiRuntime.Shutdown();
        m_input.Shutdown();
        m_renderPipeline.Shutdown(m_graphicsDevice);
        m_audio.Shutdown();
        m_graphicsDevice.Shutdown();
        m_window.Destroy();
        System::Core::Logger::Get().Shutdown();
        System::Core::CrashHandler::Uninstall();
        m_initialized = false;
    }
} // namespace Game
