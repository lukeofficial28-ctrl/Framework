#pragma once

#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/CoreTypes.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/GameConfigManager.h"
#include "Application/Scripts/Character/CombatSystem.h"

#include <Windows.h>
#include <string>

namespace Game
{
    enum class GameFlowState : Engine::u8
    {
        Title = 0,
        Playing,
        StageClear,
        GameOver
    };

    enum class GameFlowAction : Engine::u8
    {
        None = 0,
        StartTutorial,
        StartGame,
        StartExGame,
        ResumeGame,
        OpenSettings,
        CloseSettings,
        RetryBattle,
        ReturnToTitle,
        ExitGame
    };

    class GameFlowSystem final
    {
    public:
        void BindConfig(
            const Engine::Serialization::GameFlowConfig* flowCfg,
            const Engine::Serialization::CameraConfig* camCfg) noexcept
        {
            m_flowConfig = flowCfg;
            m_cameraConfig = camCfg;
        }
        void SetState(GameFlowState state) noexcept;
        void ResetToTitle(Engine::Rendering::SceneCamera& camera) noexcept;

        [[nodiscard]] GameFlowState GetState() const noexcept { return m_state; }
        [[nodiscard]] Engine::f32 GetStateTimer() const noexcept { return m_stateTimer; }
        [[nodiscard]] bool IsPlaying() const noexcept { return m_state == GameFlowState::Playing; }
        [[nodiscard]] Engine::f32 ComputeSimulationDeltaTime(Engine::f32 rawDt) const noexcept;

        void AdvanceTimer(Engine::f32 rawDt) noexcept { m_stateTimer += rawDt; }
        void UpdateTitleOrbitCamera(Engine::f32 deltaTimeSec, Engine::Rendering::SceneCamera& camera) noexcept;

        void CheckBattleOutcome(
            const Engine::Scene::World& world,
            const CombatSystem& combatSystem,
            Engine::Audio::AudioManager& audio,
            bool useStageMissions = false,
            bool allStageMissionsCleared = false);

        [[nodiscard]] GameFlowAction PollKeyboardShortcut(const System::Platform::InputDevice& input, bool exStageUnlocked = false) const noexcept;

        void UpdateReleaseWindowTitle(
            HWND hwnd,
            Engine::f32 deltaTimeSec,
            const std::string& baseTitle,
            Engine::f32 smoothedFPS,
            const Engine::Scene::World& world,
            const CombatSystem& combatSystem);

    private:
        GameFlowState m_state = GameFlowState::Title;
        Engine::f32 m_stateTimer = 0.0f;
        Engine::f32 m_titleOrbitAngle = 0.35f;
        Engine::f32 m_titleBarUpdateAccum = 0.0f;
        const Engine::Serialization::GameFlowConfig* m_flowConfig = nullptr;
        const Engine::Serialization::CameraConfig* m_cameraConfig = nullptr;
    };
} // namespace Game
