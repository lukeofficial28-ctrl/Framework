#pragma once

#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/GameConfigManager.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Application/Scripts/Stage/GameFlowSystem.h"
#include "Application/Scripts/Camera/GameCamera.h"
#include "Application/Scripts/UI/GameHUD.h"

namespace Game
{
    // Owns TitleCore theme/warp animation and MISSION CLEAR / SIGNAL LOST visual choreography.
    class CinematicChoreography final
    {
    public:
        void ResetPostProcessAndOverlays(Engine::Rendering::RenderPipeline& renderPipeline, bool resetVignetteColor = true) noexcept;
        void ResetForPlayModeEnter(Engine::Rendering::RenderPipeline& renderPipeline) noexcept;
        void ResetForSessionBegin(Engine::Rendering::RenderPipeline& renderPipeline) noexcept;
        void ResetForExitOrTitle(Engine::Rendering::RenderPipeline& renderPipeline, bool resetVignetteColor = false) noexcept;

        void BeginTitleWarp() noexcept;
        [[nodiscard]] bool IsTitleWarping() const noexcept { return m_titleWarpingToGame; }
        [[nodiscard]] Engine::f32 GetSceneFadeInAlpha() const noexcept { return m_sceneFadeInAlpha; }
        [[nodiscard]] int* GetTitleFocusIndexPtr() noexcept { return &m_titleFocusIndex; }

        // Returns true on the exact frame when warp completes and BeginGameSession() should fire.
        bool UpdateTitleWarp(
            Engine::f32 effectiveDt,
            const Engine::Serialization::GameFlowConfig& flowCfg,
            bool preloaderRunning) noexcept;

        void UpdateSceneFadeIn(
            Engine::f32 effectiveDt,
            const Engine::Serialization::GameFlowConfig& flowCfg) noexcept;

        void OnBattleOutcomeUpdated(
            GameFlowState flowState,
            bool isExStageSelected,
            bool isTutorialSelected,
            const Engine::Serialization::GameConfigManager& configManager,
            const Engine::Scene::World& world,
            BattleRecordSystem& battleRecord,
            GameCamera& gameCamera);

        void UpdateTitleCorePass(
            Engine::f32 dt,
            Engine::f32 totalTimeSec,
            Engine::f32 stateTimer,
            bool isSettingsMenuOpen,
            bool isExStageSelected,
            Engine::f32 mouseX,
            Engine::f32 mouseY,
            Engine::u32 windowWidth,
            Engine::u32 windowHeight,
            const Engine::Serialization::VisualThemeConfig& vt,
            const Engine::Serialization::GameFlowConfig& flowCfg,
            Engine::Rendering::RenderPipeline& renderPipeline) noexcept;

        void UpdateResultOverlayPass(
            Engine::f32 dt,
            Engine::f32 totalTimeSec,
            GameFlowState flowState,
            Engine::f32 stateTimer,
            const BattleRecordSystem& battleRecord,
            const Engine::Serialization::VisualThemeConfig& vt,
            const Engine::Serialization::GameFlowConfig& fc,
            Engine::Audio::AudioManager& audio,
            Engine::Rendering::RenderPipeline& renderPipeline);

        void TriggerCombatJustDodge() noexcept;
        void TriggerCombatImpactSpike(bool heavy) noexcept;
        void TriggerCombatPlayerHit(bool heavy) noexcept;
        void TriggerCombatKillFinish(bool isBoss) noexcept;
        void TriggerCombatRadialBlur(Engine::f32 strength) noexcept;

        void UpdateCombatPostProcess(
            Engine::f32 dt,
            Engine::f32 totalTimeSec,
            Engine::f32 playerHpRatio,
            Engine::Rendering::RenderPipeline& renderPipeline) noexcept;

        void PopulateHUDContext(
            bool isPlayMode,
            GameFlowState flowState,
            Engine::f32 stateTimer,
            const Engine::Serialization::GameFlowConfig& fc,
            PlayHUDContext& hudCtx) noexcept;

    private:
        bool m_clearResultCommitted = false;
        bool m_titleWarpingToGame = false;
        Engine::f32 m_titleWarpTimer = 0.0f;
        Engine::f32 m_sceneFadeInAlpha = 0.0f;

        // Live GPU TitleCore theme lerp state
        int m_titleFocusIndex = 0;
        System::Math::Vector3 m_titlePrimaryCol{ 1.00f, 0.58f, 0.16f };
        System::Math::Vector3 m_titleSecondaryCol{ 0.88f, 0.18f, 0.24f };
        System::Math::Vector3 m_titleCoreCol{ 1.00f, 0.92f, 0.72f };
        Engine::f32 m_titleSettingsBlend = 0.0f;

        // MISSION CLEAR / SIGNAL LOST choreography state
        bool m_resultRankImpactPlayed = false;
        bool m_deathImpactPlayed = false;
        Engine::f32 m_resultTickAccum = 0.0f;
        Engine::f32 m_resultChromaticSpike = 0.0f;
        Engine::f32 m_resultFlashAmount = 0.0f;
        System::Math::Vector3 m_vortexCenter{ 0.0f, 2.5f, 0.0f };

        // Live combat post-process impulses (decayed cleanly during active play)
        Engine::f32 m_combatDesat = 0.0f;
        Engine::f32 m_combatChromatic = 0.0f;
        Engine::f32 m_combatFlash = 0.0f;
        Engine::f32 m_combatVignette = 0.0f;
        Engine::f32 m_combatRadialBlur = 0.0f;
        Engine::f32 m_combatBloomBoost = 0.0f;
        System::Math::Vector3 m_combatVignetteColor{ 0.0f, 0.0f, 0.0f };
    };
} // namespace Game
