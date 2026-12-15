#pragma once

#include "Engine/Animation/Skeleton.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/BuildConfig.h"
#include "System/Core/Timer.h"
#include "System/Platform/PlatformWindow.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Application/Scripts/Character/Enemies/TrainingDecoySystem.h"
#include "Application/Scripts/Character/Player/PlayerBase.h"
#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Application/Scripts/Stage/CinematicChoreography.h"
#include "Application/Scripts/Stage/GameFlowSystem.h"
#include "Application/Scripts/Stage/UserConfig.h"
#include "Application/Scripts/Stage/StageDirector.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Rendering/MeshPreloader.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Engine/Data/GameConfigManager.h"
#include "Engine/Data/MasterDataManager.h"
#include "Engine/Data/PlayerControlsConfig.h"
#include "Application/Scripts/UI/GameHUD.h"
#include "Engine/UI/UiBackend.h"

#if WITH_EDITOR
#include "Editor/EditorApplication.h"
#endif

#include <Windows.h>
#include <filesystem>
#include <string>

namespace Game
{
    struct LaunchOptions
    {
        Engine::u64 MaxFrames = 0;
        bool BootDirectlyToExStage = false;
        bool BootInEditorMode = false; // Honored when WITH_EDITOR == 1
    };

    // Unified Runtime Host:
    // - Debug / Development (WITH_EDITOR=1): Boots directly into the Game, and Tab toggles
    //   the integrated Editor seamlessly at any time (--editor starts in Editor Mode).
    // - Release (WITH_EDITOR=0): Pure shipping game binary with zero Editor/ImGuizmo code.
    class GameApplication final : public System::Core::NonCopyable
    {
    public:
        bool Initialize(HINSTANCE instance, const LaunchOptions& options = {});
        int Run();
        void Shutdown();

    private:
        // Session, stage, and configuration lifecycle (GameAppSession.cpp)
        std::filesystem::path ResolveProjectRoot() const;
        void PopulateDefaultScene();
        void ApplyAllConfigs();
        void ApplyMasterDataToWorld();
        void ReloadAllRuntimeData();
        bool EnsureStageLoaded(bool exStage, bool tutorialStage = false);
        void ClearTransientVFXPasses();
        void BeginGameSession(bool skipIntro = false);
        void HandleGameFlowAction(GameFlowAction action);
#if WITH_EDITOR
        void OnPlayModeToggled(bool enterPlayMode, bool startFromTitle);
        void OnTestSelectedEnemyStarted(Engine::Scene::EntityId targetEnemyId);
#endif

        // Per-frame simulation, VFX, and UI pipeline (GameAppSimulation.cpp)
        void EvaluateIdleAnimators(Engine::f32 deltaTimeSec, bool skipPlayer, bool skipEnemies);
        Engine::f32 UpdatePlayModeSimulation(
            Engine::f32 dt,
            const Engine::Animation::AnimationClipTimeline& activeTimeline);
        void UpdateWorldVFXAndBarriers(Engine::f32 dt, Engine::f32 simDt, bool isPlayMode);
        PlayHUDContext BuildPlayHUDContext(bool isPlayMode);
        void DrawUIFrame(Engine::f32 dt, bool isPlayMode, PlayHUDContext& hudCtx);

        // Host lifecycle, initialization phases, hotkeys, and cursor lock (GameApplication.cpp)
        struct BootConfig
        {
            Engine::u32 Width = 1920;
            Engine::u32 Height = 1080;
            bool VSync = true;
            bool UseSplash = true;
            Engine::u32 SplashWidth = 720;
            Engine::u32 SplashHeight = 500;
            Engine::u32 SplashCompleteDelayMs = 220;
            std::filesystem::path SplashBannerPath;
        };

        void RenderSplashProgress(const BootConfig& boot, Engine::f32 progress, const char* statusText);
        bool InitWindowGraphicsAndUI(HINSTANCE instance, const BootConfig& boot, const std::filesystem::path& logsRoot);
        bool InitRuntimeDataAndRenderPipeline(const BootConfig& boot);
        void RunSplashPreloadLoop(const BootConfig& boot, std::chrono::high_resolution_clock::time_point preloadStartTime);
        void FinalizeBootModeAndNavMesh();

        [[nodiscard]] bool IsPlayModeActive() const noexcept;
        void HandleGlobalHotkeys(bool isPlayMode);
        void UpdatePlayCursorLock(bool isPaused, bool ejectCam);

        System::Platform::PlatformWindow m_window;
        System::Core::Timer m_timer;
        System::RHI::GraphicsDevice m_graphicsDevice;
        Engine::Rendering::RenderPipeline m_renderPipeline;
        Engine::Rendering::SceneCamera m_sceneCamera;
        Engine::Scene::World m_world;
        System::Platform::InputDevice m_input;
        Engine::Audio::AudioManager m_audio;
        Engine::Serialization::GameConfigManager m_configManager;
        Engine::Serialization::MasterDataManager m_masterData;
        Engine::Serialization::ActionLibrary m_actionLibrary;
        CharacterLibrary m_characterLibrary;
        StageDirector m_stageDirector;
        PlayerBase m_player;
        CombatSystem m_combatSystem;
        EnemyAISystem m_enemyAISystem;
        BattleRecordSystem m_battleRecord;
        UserConfig m_userConfig;
        Engine::Serialization::PlayerControlsConfig m_playerControls;
        GameFlowSystem m_gameFlowSystem;
        CinematicChoreography m_choreography;
        TrainingDecoySystem m_decoySystem;
        Engine::Rendering::MeshPreloader m_meshPreloader;

        bool m_isPauseMenuOpen = false;
        bool m_isSettingsMenuOpen = false;

        Engine::Scene::World m_stageSnapshotWorld;
        Engine::Rendering::SceneCamera m_stageSnapshotCamera;
        bool m_hasStageSnapshot = false;

        Engine::Animation::AnimationClipTimeline m_runtimeSlashTimeline;
        std::string m_baseWindowTitle;
        Engine::UI::UiBackend m_uiRuntime;

#if WITH_EDITOR
        Editor::EditorApplication m_editor;
        bool m_isSingleEnemyTestMode = false;
        bool m_savedShowGrid = true;
        bool m_savedShowBones = true;
        std::string m_debugFlagsBanner;
#endif

        std::filesystem::path m_projectRoot;
        std::filesystem::path m_defaultScenePath;
        std::filesystem::path m_timelinesDir;
        std::filesystem::path m_defaultTimelinePath;
        LaunchOptions m_launchOptions{};
        bool m_isExStageSelected = false;
        bool m_isTutorialSelected = false;
        Engine::f32 m_lowHpPulseTimer = 0.25f;
        std::string m_loadedStageManifestRel;
        bool m_initialized = false;
    };
} // namespace Game
