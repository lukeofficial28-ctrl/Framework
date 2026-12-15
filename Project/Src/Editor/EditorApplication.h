#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Editor/Panels/ActionStudioPanel.h"
#include "Editor/Panels/AssetBrowserPanel.h"
#include "Application/Scripts/UI/GameHUD.h"
#include "Editor/Panels/HierarchyPanel.h"
#include "Editor/Panels/InspectorPanel.h"
#include "Editor/Panels/ProfilerPanel.h"
#include "Editor/Panels/StateTreeEditorPanel.h"
#include "Editor/Panels/TestLabPanel.h"
#include "Editor/Panels/ActionTimelinePanel.h"
#include "Editor/Panels/DataDiagnosticsPanel.h"
#include "Editor/Panels/NavigationPanel.h"
#include "Editor/Panels/PlayerControlsPanel.h"
#include "Editor/Panels/VFXEditorPanel.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/RHI/GraphicsDevice.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Engine/Data/MasterDataManager.h"
#include "Application/Scripts/Character/Enemies/TrainingDecoySystem.h"

#include <Windows.h>
#include <d3d12.h>
#include <filesystem>
#include <functional>

namespace Editor
{
    enum class EditorWorkspace : Engine::u8
    {
        LevelDesign = 0,
        ActionStudio,
        TestLab,
        VFXLab
    };

    class EditorApplication final : public System::Core::NonCopyable
    {
    public:
        using PlayModeToggleCallback = std::function<void(bool enterPlayMode, bool startFromTitle)>;
        using TestSelectedEnemyCallback = std::function<void(Engine::Scene::EntityId targetEnemyId)>;
        using MasterDataReloadCallback = std::function<void()>;
        using GameFlowActionCallback = std::function<void(Game::GameFlowAction action)>;

        EditorApplication() = default;
        ~EditorApplication();

        bool Initialize(
            System::RHI::GraphicsDevice& graphicsDevice,
            const std::filesystem::path& defaultScenePath,
            const std::filesystem::path& timelinesDir,
            const std::filesystem::path& defaultTimelinePath);
        void Shutdown();

        void SetPlayModeToggleCallback(PlayModeToggleCallback callback) { m_playModeCallback = std::move(callback); }
        void SetTestSelectedEnemyCallback(TestSelectedEnemyCallback callback) { m_testSelectedEnemyCallback = std::move(callback); }
        void SetMasterDataReloadCallback(MasterDataReloadCallback callback) { m_masterDataReloadCallback = std::move(callback); }
        void SetGameFlowActionCallback(GameFlowActionCallback callback) { m_gameFlowActionCallback = std::move(callback); }

        // Boot directly into Play Mode (Title Screen) with Editor overlay hidden (Tab toggles Editor anytime)
        void SetPlayModeState(bool isPlayMode, bool showEditorOverlay) noexcept
        {
            m_isPlayMode = isPlayMode;
            m_isPaused = false;
            m_pausedByAutoOverlay = false;
            m_isEjectCamera = false;
            m_showEditorOverlayInPlay = showEditorOverlay;
            if (showEditorOverlay || !isPlayMode)
            {
                m_layoutNeedsRebuild = true;
            }
        }

        // Seamless Tab toggle between clean Game view and Live In-Game Editor overlay
        void ToggleEditorOverlayInPlay() noexcept
        {
            if (!m_isPlayMode)
            {
                m_isPlayMode = true;
                m_isPaused = false;
                m_pausedByAutoOverlay = false;
                m_isEjectCamera = false;
                m_showEditorOverlayInPlay = false;
                if (m_playModeCallback)
                {
                    m_playModeCallback(true, false);
                }
                return;
            }

            m_showEditorOverlayInPlay = !m_showEditorOverlayInPlay;
            if (m_showEditorOverlayInPlay)
            {
                m_layoutNeedsRebuild = true;
                if (m_autoPauseOnOverlayOpen && !m_isPaused)
                {
                    m_isPaused = true;
                    m_pausedByAutoOverlay = true;
                }
            }
            else
            {
                m_isEjectCamera = false;
                if (m_pausedByAutoOverlay)
                {
                    m_isPaused = false;
                    m_pausedByAutoOverlay = false;
                }
            }
        }

        [[nodiscard]] bool IsPlayMode() const noexcept { return m_isPlayMode; }
        [[nodiscard]] bool IsPaused() const noexcept { return m_isPaused; }
        [[nodiscard]] bool ConsumeStepOneFrame() noexcept
        {
            const bool step = m_stepOneFrame;
            m_stepOneFrame = false;
            return step;
        }
        [[nodiscard]] bool IsEjectCameraActive() const noexcept { return m_isPlayMode && m_isEjectCamera; }
        [[nodiscard]] bool IsInTestLab() const noexcept { return m_testLabWindow.IsInTestLab(); }
        [[nodiscard]] bool IsInVFXLab() const noexcept { return m_vfxEditorWindow.IsInVFXLab(); }
        [[nodiscard]] float GetVFXPreviewTimeScale() const noexcept { return m_vfxEditorWindow.GetPreviewTimeScale(); }
        [[nodiscard]] bool IsEditorOverlayVisible() const noexcept { return !m_isPlayMode || m_showEditorOverlayInPlay; }
        [[nodiscard]] bool IsDebugForceExUnlock() const noexcept { return m_debugForceExUnlock; }
        [[nodiscard]] bool IsDebugHitBoxesVisible() const noexcept { return m_showLiveHitBoxes; }
        [[nodiscard]] bool IsDebugGodModeEnabled() const noexcept { return m_debugGodMode; }
        [[nodiscard]] float GetDebugTimeScale() const noexcept { return m_debugTimeScale; }
        [[nodiscard]] bool WantsMouseCapture() const noexcept;
        [[nodiscard]] const Engine::Animation::AnimationClipTimeline& GetActiveTimeline() const noexcept
        {
            return m_timelineWindow.GetTimeline();
        }

        void UpdateCameraInput(
            const System::Platform::InputDevice& input,
            Engine::f32 deltaTimeSec,
            Engine::Rendering::SceneCamera& sceneCamera);

        void BeginFrame();
        void DrawUI(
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
            const Game::PlayHUDContext& playHUD);

    private:
        void DrawMainMenuBar(
            float smoothedFPS,
            System::RHI::GraphicsDevice& graphicsDevice,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Rendering::SceneCamera& sceneCamera,
            Engine::Scene::World& world,
            const Engine::Serialization::MasterDataManager& masterData,
            Game::PlayerBase& player);
        void DrawBottomStatusBar(
            float smoothedFPS,
            Engine::Rendering::RenderPipeline& renderPipeline,
            const Engine::Scene::World& world);
        void BuildWorkspaceDockLayout(unsigned int dockspaceId, float width, float height);
        void DrawViewportGizmo(
            const Engine::Rendering::SceneCamera& sceneCamera,
            Engine::Scene::World& world);

        System::RHI::GraphicsDevice* m_graphicsDevice = nullptr;
        std::filesystem::path m_defaultScenePath;
        Engine::Scene::EntityId m_selectedEntity{};

        AssetBrowserWindow m_assetBrowserWindow;
        ActionStudioWindow m_actionStudioWindow;
        TestLabWindow m_testLabWindow;
        TimelineWindow m_timelineWindow;
        ProfilerWindow m_profilerWindow;
        DataDiagnosticsWindow m_dataDiagnosticsWindow;
        NavigationWindow m_navigationWindow;
        StateTreeEditorWindow m_stateTreeEditorWindow;
        PlayerControlsWindow m_playerControlsWindow;
        VFXEditorWindow m_vfxEditorWindow;

        PlayModeToggleCallback m_playModeCallback;
        TestSelectedEnemyCallback m_testSelectedEnemyCallback;
        MasterDataReloadCallback m_masterDataReloadCallback;
        GameFlowActionCallback m_gameFlowActionCallback;

        char m_meshPathInput[260]{};
        EditorWorkspace m_workspace = EditorWorkspace::ActionStudio;
        bool m_layoutNeedsRebuild = true;
        bool m_vfxEditorInitialized = false;
        bool m_labCallbacksWired = false;
        bool m_initialized = false;
        bool m_showImGuiDemo = false;
        bool m_cameraDragActive = false;
        float m_viewportX = 0.0f;
        float m_viewportY = 0.0f;
        float m_viewportW = 0.0f;
        float m_viewportH = 0.0f;
        bool m_hasCustomViewport = false;
        bool m_isPlayMode = false;
        bool m_isPaused = false;
        bool m_pausedByAutoOverlay = false;
        bool m_autoPauseOnOverlayOpen = true;
        bool m_stepOneFrame = false;
        bool m_isEjectCamera = false;
        bool m_showEditorOverlayInPlay = false;
        bool m_debugForceExUnlock = false;
        bool m_showLiveHitBoxes = false;
        bool m_debugGodMode = false;
        float m_debugTimeScale = 1.0f;
        int m_gizmoOperation = 0; // 0: Translate, 1: Rotate, 2: Scale
        int m_gizmoMode = 0;      // 0: Local, 1: World
    };
} // namespace Editor

#endif // WITH_EDITOR
