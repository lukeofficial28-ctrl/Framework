#include "Application/Scripts/Stage/GameFlowSystem.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "System/Core/Logger.h"

#include <cmath>
#include <cstdio>

namespace Game
{
    namespace
    {
        std::wstring Utf8ToWideLocal(const std::string& utf8)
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

    void GameFlowSystem::SetState(GameFlowState state) noexcept
    {
        m_state = state;
        m_stateTimer = 0.0f;
    }

    void GameFlowSystem::ResetToTitle(Engine::Rendering::SceneCamera& camera) noexcept
    {
        m_state = GameFlowState::Title;
        m_stateTimer = 0.0f;
        m_titleOrbitAngle = 0.35f;
        UpdateTitleOrbitCamera(0.0f, camera);
    }

    Engine::f32 GameFlowSystem::ComputeSimulationDeltaTime(Engine::f32 rawDt) const noexcept
    {
        if (m_state == GameFlowState::StageClear || m_state == GameFlowState::GameOver)
        {
            const Engine::f32 scale = m_flowConfig ? m_flowConfig->EndSlowMotionScale : 0.22f;
            return rawDt * scale;
        }
        return rawDt;
    }

    void GameFlowSystem::UpdateTitleOrbitCamera(Engine::f32 deltaTimeSec, Engine::Rendering::SceneCamera& camera) noexcept
    {
        static const Engine::Serialization::CameraConfig kDefaultCam{};
        const auto& camCfg = m_cameraConfig ? *m_cameraConfig : kDefaultCam;
        m_titleOrbitAngle += deltaTimeSec * camCfg.TitleOrbitSpeed;
        const System::Math::Vector3 camPos{
            std::sin(m_titleOrbitAngle) * camCfg.TitleOrbitRadius,
            camCfg.TitleOrbitHeight + std::sin(m_titleOrbitAngle * 0.7f) * 0.6f,
            -std::cos(m_titleOrbitAngle) * camCfg.TitleOrbitRadius
        };
        camera.LookAt(camPos, camCfg.TitleOrbitLookAt);
    }

    void GameFlowSystem::CheckBattleOutcome(
        const Engine::Scene::World& world,
        const CombatSystem& combatSystem,
        Engine::Audio::AudioManager& audio,
        bool useStageMissions,
        bool allStageMissionsCleared)
    {
        if (m_state != GameFlowState::Playing)
        {
            return;
        }

        const auto* player = CharacterBase::FindPlayer(world);
        const bool stageCleared = useStageMissions
            ? allStageMissionsCleared
            : (combatSystem.GetTotalEnemyCount() > 0 && combatSystem.GetAliveEnemyCount() == 0);

        if (stageCleared)
        {
            SetState(GameFlowState::StageClear);
            audio.StopBGM();
            audio.PlayCue("StageClear");
            ENGINE_LOG_INFO("GameFlow", "STAGE CLEAR! All mission targets defeated.");
        }
        else if (player && player->Combat.Enabled && player->Combat.IsDead)
        {
            SetState(GameFlowState::GameOver);
            audio.StopBGM();
            audio.PlayCue("GameOver");
            ENGINE_LOG_INFO("GameFlow", "GAME OVER! Player defeated.");
        }
    }

    GameFlowAction GameFlowSystem::PollKeyboardShortcut(const System::Platform::InputDevice& input, bool exStageUnlocked) const noexcept
    {
        if (m_state == GameFlowState::Title)
        {
            if (exStageUnlocked && input.IsKeyTriggered('X'))
            {
                return GameFlowAction::StartExGame;
            }
            if (input.IsActionTriggered("StartGame", VK_RETURN) || input.IsKeyTriggered(VK_SPACE))
            {
                return GameFlowAction::StartGame;
            }
        }
        else if (m_state == GameFlowState::StageClear || m_state == GameFlowState::GameOver)
        {
            if (input.IsActionTriggered("RetryBattle", 'R'))
            {
                return GameFlowAction::RetryBattle;
            }
            if (input.IsActionTriggered("ReturnToTitle", 'T'))
            {
                return GameFlowAction::ReturnToTitle;
            }
        }
        return GameFlowAction::None;
    }

    void GameFlowSystem::UpdateReleaseWindowTitle(
        HWND hwnd,
        Engine::f32 deltaTimeSec,
        const std::string& baseTitle,
        Engine::f32 smoothedFPS,
        const Engine::Scene::World& world,
        const CombatSystem& combatSystem)
    {
        const Engine::f32 refreshSec = m_flowConfig ? m_flowConfig->TitleBarRefreshSec : 0.25f;
        m_titleBarUpdateAccum += deltaTimeSec;
        if (m_titleBarUpdateAccum < refreshSec)
        {
            return;
        }
        m_titleBarUpdateAccum = 0.0f;

        char statusBuf[256]{};
        if (m_state == GameFlowState::Title)
        {
            std::snprintf(statusBuf, sizeof(statusBuf), "%s - TITLE (Press ENTER/SPACE to Start)", baseTitle.c_str());
        }
        else if (m_state == GameFlowState::Playing)
        {
            const auto* player = CharacterBase::FindPlayer(world);
            const int hp = player ? static_cast<int>(player->Combat.CurrentHP) : 0;
            const int maxHp = player ? static_cast<int>(player->Combat.MaxHP) : 0;
            std::snprintf(statusBuf, sizeof(statusBuf), "%s | HP %d/%d | Enemies %u/%u | %.0f FPS",
                baseTitle.c_str(), hp, maxHp,
                combatSystem.GetAliveEnemyCount(), combatSystem.GetTotalEnemyCount(),
                smoothedFPS);
        }
        else if (m_state == GameFlowState::StageClear)
        {
            std::snprintf(statusBuf, sizeof(statusBuf), "%s - STAGE CLEAR! (Press R to Retry | T for Title)", baseTitle.c_str());
        }
        else
        {
            std::snprintf(statusBuf, sizeof(statusBuf), "%s - GAME OVER (Press R to Retry | T for Title)", baseTitle.c_str());
        }

        ::SetWindowTextW(hwnd, Utf8ToWideLocal(statusBuf).c_str());
    }
} // namespace Game
