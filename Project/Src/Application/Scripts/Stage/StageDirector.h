#pragma once

#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/Player/PlayerBase.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/HexBarrierPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <string>
#include <vector>

namespace Game
{
    struct StageWaveSpawn
    {
        std::string CharacterId;
        std::string EntityName;
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        Engine::f32 YawDeg = 180.0f;
    };

    enum class StageMissionState : Engine::u8
    {
        Locked = 0,
        Active,
        Completed
    };

    struct StageMissionDef
    {
        std::string Id;
        Engine::i32 AreaIndex = 1;
        std::string Title;
        std::string Description;
        bool AutoStart = false;
        std::string BGMOverride;
        System::Math::Vector3 TriggerCenter{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 TriggerHalfExtents{ 8.0f, 4.0f, 8.0f };
        std::vector<std::string> LockBarriers;
        std::vector<std::string> UnlockBarriersOnClear;
        std::vector<StageWaveSpawn> Waves;

        StageMissionState State = StageMissionState::Locked;
        std::vector<Engine::Scene::EntityId> SpawnedEnemyIds;
    };

    struct StageBarrierLink
    {
        std::string BarrierId;
        std::string EntityName;
        Engine::Scene::EntityId EntityId{};
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 RotationEuler{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Size{ 9.0f, 8.0f, 0.8f };
        System::Math::Vector3 Color{ 1.0f, 0.35f, 0.14f };
        bool InitialLocked = false;
    };

    struct UnlockedBarrierEvent
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 RotationEuler{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Size{ 9.0f, 8.0f, 0.8f };
        System::Math::Vector3 Color{ 0.18f, 0.86f, 1.0f };
    };

    struct StageEnergyWallVisual
    {
        std::string Name;
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 RotationEuler{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 HalfExtents{ 0.5f, 0.5f, 0.5f };
        System::Math::Vector3 Color{ 0.18f, 0.62f, 1.0f };
    };

    struct StageAmbientVfxEmitter
    {
        std::string Name;
        std::string VfxPath;
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Direction{ 0.0f, 1.0f, 0.0f };
        Engine::f32 IntervalSec = 0.50f;
        Engine::f32 ActiveRange = 42.0f;
        Engine::f32 TimerSec = 0.0f;
    };

    struct StageAmbientArcEmitter
    {
        std::string Name;
        System::Math::Vector3 StartPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 EndPos{ 0.0f, 1.0f, 0.0f };
        System::Math::Vector3 Color{ 0.35f, 0.88f, 1.0f };
        Engine::f32 HalfWidth = 0.16f;
        Engine::f32 LifetimeSec = 0.18f;
        Engine::f32 IntervalSec = 2.4f;
        Engine::f32 ActiveRange = 44.0f;
        Engine::f32 TimerSec = 0.0f;
    };

    struct StageFlickerLightRef
    {
        std::string EntityName;
        Engine::f32 BaseIntensity = 1.5f;
        Engine::f32 Phase = 0.0f;
        bool IsSparkFlicker = false;
    };

    enum class TutorialStep : Engine::u8
    {
        Inactive = 0,
        LockOn,
        Combo4,
        StanceSwitch,
        JumpPlunge,
        DashAttack,
        JustDodgeCounter,
        UltFinish,
        Completed
    };

    // Unified, modular Stage Loader & Area/Barrier Mission Director.
    // Replaces scattered Trigger/Barrier/Spawn/Mission scripts with one clean data-driven system.
    class StageDirector final
    {
    public:
        bool LoadStage(
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& stageManifestRelPath,
            const CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera);

        void ResetForPlay(
            const CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Audio::AudioManager& audioManager);

        void Update(
            Engine::f32 deltaTimeSec,
            const CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Audio::AudioManager& audioManager,
            PlayerBase& playerBase);

        void DrawEnergyBarriers(
            const Engine::Scene::World& world,
            Engine::Rendering::DebugPass& DebugPass,
            Engine::f32 timeSec) const;

        // Submits all perimeter walls & locked passage gates to the dedicated HexBarrierPass shader
        void SubmitHexBarriers(
            const Engine::Scene::World& world,
            Engine::Rendering::HexBarrierPass& hexPass) const;

        // Ticks ruined-world ambient VFX (embers, smoke plumes, sparks, ash), electric arcs & flickering fire lights
        void UpdateEnvironmentAtmosphere(
            Engine::f32 deltaTimeSec,
            Engine::Scene::World& world,
            const Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::ArcBoltPass& arcBoltPass,
            Engine::Audio::AudioManager* audioManager = nullptr);

        // Collects all unique glTF model paths required by Stage1 (props + all waves) for background preloading
        [[nodiscard]] std::vector<std::string> CollectStageModelPaths(
            const Engine::Scene::World& world,
            const CharacterLibrary& characterLibrary) const;

        bool TeleportPlayerToArea(
            Engine::i32 areaIndex,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera);

        [[nodiscard]] bool IsStageLoaded() const noexcept { return m_loaded; }
        [[nodiscard]] bool AreAllMissionsCompleted() const noexcept;
        [[nodiscard]] Engine::u32 GetTotalMissionEnemies() const noexcept { return m_totalStageEnemies; }
        [[nodiscard]] Engine::u32 GetDefeatedMissionEnemies() const noexcept { return m_defeatedStageEnemies; }
        [[nodiscard]] const std::string& GetStageBGMKey() const noexcept { return m_stageBGMKey; }
        [[nodiscard]] const std::string& GetActiveBannerTitle() const noexcept { return m_bannerTitle; }
        [[nodiscard]] const std::string& GetActiveBannerSubtitle() const noexcept { return m_bannerSubtitle; }
        [[nodiscard]] Engine::f32 GetBannerTimer() const noexcept { return m_bannerTimer; }
        [[nodiscard]] bool GetNextLockedAreaWaypoint(System::Math::Vector3& outPos) const noexcept;
        [[nodiscard]] std::vector<UnlockedBarrierEvent> ConsumeUnlockedBarrierEvents() noexcept;

        // 7-Step Comprehensive Tutorial Protocol HUD queries
        [[nodiscard]] bool IsTutorialActive() const noexcept { return m_tutorialStep >= TutorialStep::LockOn && m_tutorialStep <= TutorialStep::UltFinish; }
        [[nodiscard]] Engine::i32 GetTutorialStepIndex() const noexcept { return IsTutorialActive() ? static_cast<Engine::i32>(m_tutorialStep) : 0; }
        [[nodiscard]] static constexpr Engine::i32 GetTutorialTotalSteps() noexcept { return 7; }
        [[nodiscard]] const std::string& GetTutorialTitle() const noexcept { return m_tutorialTitle; }
        [[nodiscard]] const std::string& GetTutorialSubtitle() const noexcept { return m_tutorialSubtitle; }
        [[nodiscard]] bool IsTutorialStepClearedFlash() const noexcept { return m_tutorialClearFlashTimer > 0.0f; }
        [[nodiscard]] Engine::i32 GetTutorialComboProgress() const noexcept { return m_tutorialComboProgress; }
        [[nodiscard]] bool GetTutorialSwappedSpeed() const noexcept { return m_tutorialSwappedSpeed; }
        [[nodiscard]] bool GetTutorialSwappedHeavy() const noexcept { return m_tutorialSwappedHeavy; }
        [[nodiscard]] bool GetTutorialJustDodgeDone() const noexcept { return m_tutorialJustDodgeDone; }

    private:
        void UpdateTutorial(
            Engine::f32 deltaTimeSec,
            Engine::Scene::World& world,
            Engine::Audio::AudioManager& audioManager,
            PlayerBase& playerBase);
        void RefreshTutorialTexts();
        void SetBarrierLocked(Engine::Scene::World& world, const std::string& barrierId, bool locked);
        void StartMission(
            std::size_t index,
            const CharacterLibrary& characterLibrary,
            Engine::Scene::World& world,
            Engine::Audio::AudioManager& audioManager);
        void ShowBanner(const std::string& title, const std::string& subtitle, Engine::f32 durationSec = 3.5f);

        bool m_loaded = false;
        std::string m_stageId;
        std::string m_stageBGMKey = "bgm_battle";
        std::vector<StageMissionDef> m_missions;
        std::vector<StageBarrierLink> m_barriers;
        std::vector<StageEnergyWallVisual> m_energyWalls;
        std::vector<StageAmbientVfxEmitter> m_ambientVfxEmitters;
        std::vector<StageAmbientArcEmitter> m_ambientArcEmitters;
        std::vector<StageFlickerLightRef> m_flickerLights;
        std::string m_ambientAshVfxPath = "Assets/VFX/vfx_env_ash_fall.json";
        Engine::f32 m_atmosphereTimeSec = 0.0f;
        Engine::f32 m_ashSpawnTimerSec = 0.0f;
        Engine::u32 m_atmosphereRng = 0x5EED1234u;
        Engine::u32 m_totalStageEnemies = 0;
        Engine::u32 m_defeatedStageEnemies = 0;

        std::string m_bannerTitle;
        std::string m_bannerSubtitle;
        Engine::f32 m_bannerTimer = 0.0f;
        std::vector<UnlockedBarrierEvent> m_unlockedBarrierEvents;

        // 8-Step Tutorial Protocol state
        TutorialStep m_tutorialStep = TutorialStep::Inactive;
        Engine::i32 m_tutorialComboProgress = 0;
        Engine::u32 m_tutorialJustDodgeBaseline = 0;
        bool m_tutorialSwappedSpeed = false;
        bool m_tutorialSwappedHeavy = false;
        bool m_tutorialJustDodgeDone = false;
        Engine::f32 m_tutorialClearFlashTimer = 0.0f;
        bool m_tutorialUltFilled = false;
        std::string m_tutorialTitle;
        std::string m_tutorialSubtitle;
    };
} // namespace Game
