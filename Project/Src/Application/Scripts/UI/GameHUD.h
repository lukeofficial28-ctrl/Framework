#pragma once

#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/BuildConfig.h"
#include "System/Platform/PlatformWindow.h"
#include "Engine/Rendering/PostProcessPipeline.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/PlayerControlsConfig.h"
#include "Application/Scripts/Camera/GameCamera.h"
#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Application/Scripts/Stage/GameFlowSystem.h"
#include "Application/Scripts/Stage/UserConfig.h"

#include <functional>
#include <vector>

struct ImFont;

namespace Game
{
    struct GameHUDFonts
    {
        ImFont* Small     = nullptr; // 14px crisp label/keycap
        ImFont* Body      = nullptr; // 18px clean UI body
        ImFont* Subhead   = nullptr; // 24px button/section title
        ImFont* Display   = nullptr; // 34px heading / damage / banner
        ImFont* Large     = nullptr; // 54px combo digits / titles
        ImFont* Hero      = nullptr; // 84px rank stamp / hero logo
        ImFont* Telemetry = nullptr; // 16px crisp monospace numeric
    };

    struct PlayHUDContext
    {
        const std::vector<Game::DamagePopup>* DamagePopups = nullptr;
        const std::vector<Game::DamageDirectionIndicator>* DamageDirIndicators = nullptr;
        const char* PlayerCombatStateName = "IDLE";
        Engine::Scene::EntityId LockedTargetId{};
        Engine::u32 ComboCount = 0;
        Engine::u32 MaxCombo = 0;
        Engine::f32 ComboTimerRatio = 0.0f;
        Engine::f32 TotalTimeSec = 0.0f;
        Game::GameFlowState FlowState = Game::GameFlowState::Playing;
        Engine::u32 TotalEnemies = 0;
        Engine::u32 AliveEnemies = 0;
        Engine::u32 DefeatedEnemies = 0;
        Engine::f32 BattleElapsedSeconds = 0.0f;
        Engine::f32 FlowStateTimer = 0.0f;
        const char* MissionBannerTitle = nullptr;
        const char* MissionBannerSubtitle = nullptr;
        Engine::f32 MissionBannerTimer = 0.0f;
        bool HasNextAreaWaypoint = false;
        System::Math::Vector3 NextAreaWaypointPos{ 0.0f, 0.0f, 0.0f };
        Engine::f32 UltPoints = 0.35f;
        Engine::f32 FlashCounterWindowRatio = 0.0f;
        Engine::i32 DodgeCharges = 2;
        Engine::i32 MaxDodgeCharges = 2;
        Engine::f32 DodgeChargeRegenRatio = 1.0f;
        Engine::f32 PlungeCooldownRemaining = 0.0f;
        Engine::f32 PlungeCooldownRatio = 1.0f;
        Engine::f32 PoiseBreakDurationSec = 3.2f;

        // Active Weapon Style HUD (GreatSword / DualBlades)
        const char* EquippedWeaponId = "weapon_greatsword";
        const char* EquippedWeaponName = "Astral GreatSword";
        Engine::f32 WeaponSwapFlashTimer = 0.0f;

        // Subtle Dev-only Editor hint & active debug flags (always false/null in Release)
        bool ShowEditorHintBadge = false;
        const char* ActiveDebugFlagsText = nullptr;

        // Tutorial Protocol HUD (7-Step Structured State)
        const char* TutorialTitle = nullptr;
        const char* TutorialSubtitle = nullptr;
        bool TutorialStepClearedFlash = false;
        Engine::i32 TutorialStepIndex = 0;
        Engine::i32 TutorialTotalSteps = 7;
        Engine::i32 TutorialComboProgress = 0;
        bool TutorialSwappedSpeed = false;
        bool TutorialSwappedHeavy = false;
        bool TutorialJustDodgeDone = false;

        // UI User Preferences (live from UserConfig)
        Game::GameLanguage Language = Game::GameLanguage::Japanese;
        Engine::f32 HUDScale = 1.0f;
        bool ShowControlHints = false;

        // Battle Record (S/A/B/C Rank Result & Title Best Record)
        const Game::BattleRecordSystem* BattleRecord = nullptr;
        Game::BattleRecordSystem* BattleRecordMutPtr = nullptr;
        bool IsTutorialCleared = false;
        bool IsTutorialStageActive = false;
        bool IsExStageUnlocked = false;
        bool IsExStageActive = false;

        // Pause, Settings, Preload & Cinematic Result state + live runtime targets
        bool IsPauseMenuOpen = false;
        bool IsSettingsMenuOpen = false;
        Engine::f32 TitleTransitionProgress = 0.0f; // 0..1 warp supernova transition from Title -> Game
        Engine::f32 SceneFadeInAlpha = 0.0f;        // 1..0 smooth post-warp fade-in entering Stage1
        bool IsPreloading = false;
        Engine::f32 PreloadProgress = 1.0f;
        int* OutTitleFocusIndex = nullptr;

        // Shared layout/animation values matching GPU ResultOverlayPass (MISSION CLEAR / SIGNAL LOST)
        Engine::f32 ResultBannerCenterY = 0.48f;
        Engine::f32 ResultBannerAlpha = 0.0f;
        Engine::f32 ResultTelemetryAlpha = 0.0f;
        Engine::f32 ResultCountProgress = 0.0f;
        Engine::f32 ResultRankStamp = 0.0f;
        Engine::f32 ResultMenuAlpha = 0.0f;
        Engine::f32 ResultHexCenterX = 0.855f;

        Game::GameCamera* GameCameraPtr = nullptr;
        Engine::Audio::AudioManager* AudioPtr = nullptr;
        Engine::Rendering::PostProcessSystem* PostProcessPtr = nullptr;
        System::Platform::PlatformWindow* WindowPtr = nullptr;
        Game::UserConfig* UserConfigPtr = nullptr;
        Engine::Serialization::PlayerControlsConfig* PlayerControlsPtr = nullptr;
        System::Platform::InputDevice* InputPtr = nullptr;
        bool* AutoSwitchLockOnPtr = nullptr;

        // Effective viewport rect (matches Central DockSpace node when Editor panels are visible)
        Engine::f32 ViewportX = 0.0f;
        Engine::f32 ViewportY = 0.0f;
        Engine::f32 ViewportW = 0.0f;
        Engine::f32 ViewportH = 0.0f;
        bool HasCustomViewport = false;
    };

    class GameHUDRenderer final
    {
    public:
        static void SetFonts(const GameHUDFonts& fonts) noexcept;
        static const GameHUDFonts& GetFonts() noexcept;

        static void DrawCombatHUD(
            const Engine::Rendering::SceneCamera& sceneCamera,
            const Engine::Scene::World& world,
            const PlayHUDContext& playHUD);

        static void DrawGameFlowOverlays(
            const PlayHUDContext& playHUD,
            const std::function<void(Game::GameFlowAction)>& actionCallback);
    };
} // namespace Game
