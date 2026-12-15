#pragma once

#include "System/Core/BuildConfig.h"

#if WITH_EDITOR

#include "Engine/Rendering/RenderPipeline.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/Enemies/TrainingDecoySystem.h"

#include <functional>
#include <string>
#include <vector>

namespace Editor
{
    class TestLabWindow final
    {
    public:
        struct DiscoveredModelEntry
        {
            std::string RelativePath;
            std::string DisplayLabel;
            std::string MatchedCharId;
            bool IsPlayerFolder = false;
        };

        using EnterPlayCallback = std::function<void(bool enterPlayMode, bool startFromTitle)>;

        void SetEnterPlayCallback(EnterPlayCallback cb) { m_enterPlayCb = std::move(cb); }

        void RefreshDiscoveredAssets(
            const Game::CharacterLibrary& characterLibrary,
            const Engine::Serialization::ActionLibrary& actionLibrary);

        void LaunchLabForCharacter(
            const std::string& characterId,
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& outSelectedEntity);

        void Draw(
            float deltaTimeSec,
            bool isPlayMode,
            bool& inOutPaused,
            bool& outStepOneFrame,
            bool& inOutEjectCamera,
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Rendering::RenderPipeline& renderPipeline,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& inOutSelectedEntity);

        [[nodiscard]] bool IsInTestLab() const noexcept { return m_inTestLab; }

    private:
        void CaptureMainSceneSnapshotIfNeeded(
            const Engine::Scene::World& world,
            const Engine::Rendering::SceneCamera& camera);
        void BuildBaseLabScene(
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem);
        void ApplyLabLightingTheme(Engine::Scene::World& world) const;
        void ReturnToMainScene(
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& outSelectedEntity);

        void LaunchPlayerCombatLab(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& outSelectedEntity);
        void LaunchEnemyModelLab(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& outSelectedEntity);
        void LaunchVisualShowcaseLab(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Game::TrainingDecoySystem& decoySystem,
            Engine::Scene::EntityId& outSelectedEntity);

        void SpawnSelectedLabPlayer(
            const Game::CharacterLibrary& characterLibrary,
            Engine::Serialization::ActionLibrary& actionLibrary,
            Engine::Scene::World& world,
            const System::Math::Vector3& position,
            float overrideMaxHP,
            Engine::Scene::EntityId* outPlayerId = nullptr) const;

        Engine::Scene::World m_savedMainWorld;
        Engine::Rendering::SceneCamera m_savedMainCamera;
        bool m_hasSavedMainScene = false;
        bool m_inTestLab = false;
        bool m_wasInTestLabNav = false;

        // Auto-scanned assets under Assets/Art/Characters & Assets/Art/Weapons (zero hardcoding)
        bool m_assetsScanned = false;
        std::vector<DiscoveredModelEntry> m_playerModels;
        std::vector<DiscoveredModelEntry> m_enemyModels;
        std::vector<DiscoveredModelEntry> m_weaponModels;

        // Player Lab config
        std::string m_selectedPlayerModelPath;
        int m_selectedWeaponMode = 0; // 0: Auto (character.json), 1: None, 2+: m_weaponModels[idx-2]
        int m_decoyCount = 1;
        std::string m_selectedDecoyModelPath; // empty = Primitive:EnemyHumanoid
        int m_decoyMovePattern = 0;
        bool m_decoyImmortal = true;
        bool m_decoyCanAttack = false; // Allow LabDecoy to perform Omen -> Attack for dodge/telegraph testing

        // Enemy / Showcase Lab config
        std::string m_selectedEnemyCharId = "Cat";
        std::string m_selectedEnemyRawModelPath; // non-empty when inspecting an unregistered .gltf under Assets/Art/Characters
        std::string m_selectedShowcasePath;      // relative path under Assets/Art/Characters or Assets/Art/Weapons
        bool m_autoRotateShowcase = true;
        float m_showcaseRotateSpeed = 35.0f;
        float m_lightYawDeg = -35.0f;
        float m_lightPitchDeg = 46.0f;
        int m_studioThemeIdx = 0; // 0: Dark Studio (default), 1: Neutral Slate, 2: Bright Studio

        std::string m_statusMessage;
        EnterPlayCallback m_enterPlayCb;
    };
} // namespace Editor

#endif // WITH_EDITOR
