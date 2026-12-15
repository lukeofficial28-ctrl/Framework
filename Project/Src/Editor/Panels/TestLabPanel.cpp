#include "Editor/Panels/TestLabPanel.h"

#if WITH_EDITOR

#include "Editor/EditorWindowIds.h"
#include "Engine/AI/NavigationSystem.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>

namespace Editor
{
    namespace
    {
        constexpr const char* kMovePatternLabels[] =
        {
            "静止 (その場で待機)",
            "左右ステップ移動",
            "円軌道で周回",
            "前後往復"
        };

        std::string NormalizeSlashes(std::string s)
        {
            std::replace(s.begin(), s.end(), '\\', '/');
            return s;
        }

        std::string ToLowerCopy(std::string s)
        {
            std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            return s;
        }

        bool IsGltfExtension(const std::filesystem::path& p)
        {
            const std::string ext = ToLowerCopy(p.extension().string());
            return (ext == ".gltf" || ext == ".glb");
        }

        std::string StripPrefixCaseInsensitive(const std::string& path, const std::string& prefix)
        {
            const std::string lowPath = ToLowerCopy(path);
            const std::string lowPref = ToLowerCopy(prefix);
            if (lowPath.rfind(lowPref, 0) == 0 && path.size() > prefix.size())
            {
                return path.substr(prefix.size());
            }
            return path;
        }

        void AttachOrRemoveWeapon(
            Engine::Scene::World& world,
            const std::string& ownerName,
            const System::Math::Vector3& ownerPos,
            const std::string& weaponModelPath,
            const std::string& attachBoneName)
        {
            const std::string weaponName = ownerName + "_Weapon";
            if (weaponModelPath.empty())
            {
                if (auto* existing = world.FindEntityByName(weaponName))
                {
                    world.DestroyEntity(existing->Id);
                }
                return;
            }

            if (auto* existing = world.FindEntityByName(weaponName))
            {
                existing->MeshRenderer.Enabled = true;
                existing->MeshRenderer.MeshAssetPath = weaponModelPath;
                existing->Transform.AttachParentName = ownerName;
                existing->Transform.AttachBoneName = attachBoneName;
                existing->Transform.UseDirectWorldMatrix = true;
            }
            else
            {
                const auto wid = world.CreateEntity(weaponName);
                if (auto* w = world.FindEntity(wid))
                {
                    w->Transform.Position = ownerPos;
                    w->Transform.AttachParentName = ownerName;
                    w->Transform.AttachBoneName = attachBoneName;
                    w->Transform.UseDirectWorldMatrix = true;
                    w->MeshRenderer.Enabled = true;
                    w->MeshRenderer.MeshAssetPath = weaponModelPath;
                    w->MeshRenderer.CastShadow = true;
                }
            }
        }
    } // namespace

    void TestLabWindow::RefreshDiscoveredAssets(
        const Game::CharacterLibrary& characterLibrary,
        const Engine::Serialization::ActionLibrary& actionLibrary)
    {
        m_playerModels.clear();
        m_enemyModels.clear();
        m_weaponModels.clear();

        std::error_code ec;
        const std::filesystem::path charsRoot("Assets/Art/Characters");
        if (std::filesystem::exists(charsRoot, ec))
        {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(charsRoot, ec))
            {
                if (!entry.is_regular_file() || !IsGltfExtension(entry.path()))
                {
                    continue;
                }

                DiscoveredModelEntry item{};
                item.RelativePath = NormalizeSlashes(entry.path().generic_string());
                const std::string low = ToLowerCopy(item.RelativePath);
                item.IsPlayerFolder = (low.find("assets/art/characters/player/") == 0);

                if (const auto* arch = characterLibrary.FindByModelPath(item.RelativePath))
                {
                    item.MatchedCharId = arch->CharacterId;
                }
                else if (const auto* set = actionLibrary.FindActionSetByModelPath(item.RelativePath))
                {
                    item.MatchedCharId = set->CharacterId;
                }

                if (item.IsPlayerFolder)
                {
                    item.DisplayLabel = StripPrefixCaseInsensitive(item.RelativePath, "Assets/Art/Characters/Player/");
                    m_playerModels.push_back(std::move(item));
                }
                else
                {
                    item.DisplayLabel = StripPrefixCaseInsensitive(item.RelativePath, "Assets/Art/Characters/Enemies/");
                    item.DisplayLabel = StripPrefixCaseInsensitive(item.DisplayLabel, "Assets/Art/Characters/");
                    m_enemyModels.push_back(std::move(item));
                }
            }
        }

        const std::filesystem::path weaponsRoot("Assets/Art/Weapons");
        if (std::filesystem::exists(weaponsRoot, ec))
        {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(weaponsRoot, ec))
            {
                if (!entry.is_regular_file() || !IsGltfExtension(entry.path()))
                {
                    continue;
                }
                DiscoveredModelEntry item{};
                item.RelativePath = NormalizeSlashes(entry.path().generic_string());
                item.DisplayLabel = StripPrefixCaseInsensitive(item.RelativePath, "Assets/Art/Weapons/");
                m_weaponModels.push_back(std::move(item));
            }
        }

        auto byPath = [](const DiscoveredModelEntry& a, const DiscoveredModelEntry& b)
        {
            return a.RelativePath < b.RelativePath;
        };
        std::sort(m_playerModels.begin(), m_playerModels.end(), byPath);
        std::sort(m_enemyModels.begin(), m_enemyModels.end(), byPath);
        std::sort(m_weaponModels.begin(), m_weaponModels.end(), byPath);

        // Ensure valid default selections
        auto pathExistsIn = [](const std::vector<DiscoveredModelEntry>& list, const std::string& p)
        {
            return std::any_of(list.begin(), list.end(), [&](const DiscoveredModelEntry& e) { return e.RelativePath == p; });
        };

        if (m_selectedPlayerModelPath.empty() || !pathExistsIn(m_playerModels, m_selectedPlayerModelPath))
        {
            if (const auto* playerArch = characterLibrary.FindById("Player"); playerArch && !playerArch->ModelAssetPath.empty())
            {
                m_selectedPlayerModelPath = NormalizeSlashes(playerArch->ModelAssetPath);
            }
            else if (!m_playerModels.empty())
            {
                m_selectedPlayerModelPath = m_playerModels.front().RelativePath;
            }
        }

        if (m_selectedDecoyModelPath.empty() && !m_enemyModels.empty())
        {
            // Default decoy: Cat if present, otherwise first discovered enemy model
            const auto catIt = std::find_if(m_enemyModels.begin(), m_enemyModels.end(), [](const DiscoveredModelEntry& e)
            {
                return e.MatchedCharId == "Cat";
            });
            m_selectedDecoyModelPath = (catIt != m_enemyModels.end()) ? catIt->RelativePath : m_enemyModels.front().RelativePath;
        }

        if (m_selectedWeaponMode >= static_cast<int>(m_weaponModels.size()) + 2)
        {
            m_selectedWeaponMode = 0;
        }

        if (m_selectedShowcasePath.empty())
        {
            if (!m_enemyModels.empty()) m_selectedShowcasePath = m_enemyModels.front().RelativePath;
            else if (!m_playerModels.empty()) m_selectedShowcasePath = m_playerModels.front().RelativePath;
        }

        m_assetsScanned = true;
        ENGINE_LOG_INFO(
            "TestLab",
            "Discovered assets under Assets/Art/Characters & Weapons: " +
                std::to_string(m_playerModels.size()) + " player(s), " +
                std::to_string(m_enemyModels.size()) + " enemy/other model(s), " +
                std::to_string(m_weaponModels.size()) + " weapon(s).");
    }

    void TestLabWindow::SpawnSelectedLabPlayer(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Scene::World& world,
        const System::Math::Vector3& position,
        float overrideMaxHP,
        Engine::Scene::EntityId* outPlayerId) const
    {
        const std::string desiredModel = m_selectedPlayerModelPath;
        const Game::CharacterArchetype* matchedArch = desiredModel.empty()
            ? characterLibrary.FindById("Player")
            : characterLibrary.FindByModelPath(desiredModel);
        const Game::CharacterArchetype* fallbackPlayerArch = characterLibrary.FindById("Player");

        Engine::Scene::EntityId pid{};
        std::string attachBone = "Hand_R";
        std::string autoWeaponPath;

        if (matchedArch)
        {
            pid = Game::CharacterBase::SpawnCharacter(world, *matchedArch, "PlayerCharacter", position, 0.0f);
            attachBone = matchedArch->WeaponAttachBone.empty() ? "Hand_R" : matchedArch->WeaponAttachBone;
            autoWeaponPath = matchedArch->WeaponModelPath;
        }
        else if (fallbackPlayerArch)
        {
            // Unregistered new Player type .gltf: inherit Player stats/clips & swap model so it is immediately playable in Lab!
            Game::CharacterArchetype variant = *fallbackPlayerArch;
            if (!desiredModel.empty())
            {
                variant.ModelAssetPath = desiredModel;
            }
            pid = Game::CharacterBase::SpawnCharacter(world, variant, "PlayerCharacter", position, 0.0f);
            attachBone = variant.WeaponAttachBone.empty() ? "Hand_R" : variant.WeaponAttachBone;
            autoWeaponPath = variant.WeaponModelPath;
        }
        else
        {
            const auto* playerSet = actionLibrary.FindActionSet("Player");
            const std::string fallbackModel = !desiredModel.empty()
                ? desiredModel
                : ((playerSet && !playerSet->ModelAssetPath.empty())
                    ? playerSet->ModelAssetPath
                    : "Assets/Art/Characters/Player/Sword/Sword_Player.gltf");
            pid = world.CreateEntity("PlayerCharacter");
            if (auto* p = world.FindEntity(pid))
            {
                p->Transform.Position = position;
                p->Transform.Dirty = true;
                p->MeshRenderer.Enabled = true;
                p->MeshRenderer.MeshAssetPath = fallbackModel;
                p->Animator.Enabled = true;
                p->Animator.ActiveClipName = "Idle";
                p->Combat.Enabled = true;
                p->Combat.Team = Engine::Scene::CombatTeam::Player;
                p->Combat.MaxHP = 300.0f;
                p->Combat.CurrentHP = 300.0f;
            }
        }

        if (auto* p = world.FindEntity(pid); p && overrideMaxHP > 0.0f)
        {
            p->Combat.MaxHP = overrideMaxHP;
            p->Combat.CurrentHP = overrideMaxHP;
        }

        // Apply weapon override from Test Lab selector
        if (m_selectedWeaponMode == 1)
        {
            AttachOrRemoveWeapon(world, "PlayerCharacter", position, "", attachBone);
        }
        else if (m_selectedWeaponMode >= 2)
        {
            const std::size_t wIdx = static_cast<std::size_t>(m_selectedWeaponMode - 2);
            if (wIdx < m_weaponModels.size())
            {
                AttachOrRemoveWeapon(world, "PlayerCharacter", position, m_weaponModels[wIdx].RelativePath, attachBone);
            }
        }
        else if (!autoWeaponPath.empty())
        {
            AttachOrRemoveWeapon(world, "PlayerCharacter", position, autoWeaponPath, attachBone);
        }

        if (outPlayerId)
        {
            *outPlayerId = pid;
        }
    }

    void TestLabWindow::CaptureMainSceneSnapshotIfNeeded(
        const Engine::Scene::World& world,
        const Engine::Rendering::SceneCamera& camera)
    {
        if (!m_inTestLab)
        {
            m_savedMainWorld = world;
            m_savedMainCamera = camera;
            m_hasSavedMainScene = true;
        }
    }

    void TestLabWindow::BuildBaseLabScene(
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem)
    {
        CaptureMainSceneSnapshotIfNeeded(world, camera);
        decoySystem.Clear();
        world.Clear();

        auto& env = world.GetEnvironment();
        env.ClearColor = { 0.08f, 0.10f, 0.14f, 1.0f };
        env.AmbientSkyColor = { 0.36f, 0.44f, 0.58f };
        env.AmbientGroundColor = { 0.15f, 0.14f, 0.13f };

        // Dark Studio default: matte charcoal floor + balanced light so debug wireframes, bones & VFX pop with high contrast!
        {
            const auto id = world.CreateEntity("LabFloor");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, -0.015f, 0.0f };
                rec->Transform.Scale = { 4.5f, 1.0f, 4.5f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Plane";
                rec->MeshRenderer.BaseColor = { 0.038f, 0.044f, 0.056f, 1.0f };
                rec->MeshRenderer.Metallic = 0.02f;
                rec->MeshRenderer.Roughness = 0.94f;
            }
        }

        // Directional Key Light
        {
            const auto id = world.CreateEntity("LabKeyLight");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, 12.0f, 0.0f };
                rec->Transform.RotationEuler = {
                    DirectX::XMConvertToRadians(m_lightPitchDeg),
                    DirectX::XMConvertToRadians(m_lightYawDeg),
                    0.0f
                };
                rec->Transform.Dirty = true;
                rec->DirectionalLight.Enabled = true;
                rec->DirectionalLight.Color = { 0.96f, 0.97f, 1.00f };
                rec->DirectionalLight.Intensity = 1.45f;
            }
        }

        ApplyLabLightingTheme(world);
        camera.LookAt({ 0.0f, 3.6f, -8.0f }, { 0.0f, 1.2f, 1.0f });
        world.UpdateTransforms();
        m_inTestLab = true;
    }

    void TestLabWindow::ApplyLabLightingTheme(Engine::Scene::World& world) const
    {
        auto& env = world.GetEnvironment();
        System::Math::Vector4 floorCol{ 0.038f, 0.044f, 0.056f, 1.0f };
        float keyIntensity = 1.45f;

        if (m_studioThemeIdx == 0)
        {
            env.ClearColor = { 0.035f, 0.044f, 0.062f, 1.0f };
            env.AmbientSkyColor = { 0.16f, 0.21f, 0.30f };
            env.AmbientGroundColor = { 0.06f, 0.065f, 0.075f };
            floorCol = { 0.038f, 0.044f, 0.056f, 1.0f };
            keyIntensity = 1.45f;
        }
        else if (m_studioThemeIdx == 1)
        {
            env.ClearColor = { 0.06f, 0.075f, 0.105f, 1.0f };
            env.AmbientSkyColor = { 0.24f, 0.30f, 0.40f };
            env.AmbientGroundColor = { 0.10f, 0.10f, 0.11f };
            floorCol = { 0.085f, 0.098f, 0.120f, 1.0f };
            keyIntensity = 1.75f;
        }
        else
        {
            env.ClearColor = { 0.10f, 0.12f, 0.16f, 1.0f };
            env.AmbientSkyColor = { 0.34f, 0.40f, 0.50f };
            env.AmbientGroundColor = { 0.15f, 0.15f, 0.16f };
            floorCol = { 0.18f, 0.20f, 0.24f, 1.0f };
            keyIntensity = 2.15f;
        }

        if (auto* floor = world.FindEntityByName("LabFloor"))
        {
            floor->MeshRenderer.BaseColor = floorCol;
        }
        if (auto* light = world.FindEntityByName("LabKeyLight"))
        {
            light->DirectionalLight.Intensity = keyIntensity;
        }
    }

    void TestLabWindow::ReturnToMainScene(
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem,
        Engine::Scene::EntityId& outSelectedEntity)
    {
        if (m_enterPlayCb)
        {
            m_enterPlayCb(false, false);
        }
        decoySystem.Clear();
        if (m_hasSavedMainScene)
        {
            world = m_savedMainWorld;
            camera = m_savedMainCamera;
            world.UpdateTransforms();
            m_hasSavedMainScene = false;
        }
        m_inTestLab = false;
        outSelectedEntity = {};
        m_statusMessage = "Returned safely to Main Scene.";
        ENGINE_LOG_INFO("TestLab", "Exited Test Lab and restored Main Scene.");
    }

    void TestLabWindow::LaunchPlayerCombatLab(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem,
        Engine::Scene::EntityId& outSelectedEntity)
    {
        if (!m_assetsScanned || ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
        }
        if (m_enterPlayCb) m_enterPlayCb(false, false);
        BuildBaseLabScene(world, camera, decoySystem);

        // Spawn the selected real game Player variant (with attached weapon)
        SpawnSelectedLabPlayer(characterLibrary, actionLibrary, world, { 0.0f, 0.0f, -2.5f }, 0.0f, &outSelectedEntity);

        // Spawn Training Decoys (using dynamically discovered enemy glTF or lightweight block dummy)
        const std::string decoyModel = m_selectedDecoyModelPath.empty()
            ? "Primitive:EnemyHumanoid"
            : m_selectedDecoyModelPath;
        const bool isGLTF = (decoyModel.find(".gltf") != std::string::npos || decoyModel.find(".glb") != std::string::npos);
        const Game::CharacterArchetype* decoyArch = isGLTF ? characterLibrary.FindByModelPath(decoyModel) : nullptr;

        for (int i = 0; i < m_decoyCount; ++i)
        {
            const float xOff = (m_decoyCount == 1) ? 0.0f : ((static_cast<float>(i) - 0.5f * static_cast<float>(m_decoyCount - 1)) * 3.0f);
            const System::Math::Vector3 pos{ xOff, 0.0f, 2.5f };
            const std::string decoyName = "LabDecoy_" + std::to_string(i + 1);
            Engine::Scene::EntityId did{};
            if (decoyArch)
            {
                did = Game::CharacterBase::SpawnCharacter(world, *decoyArch, decoyName, pos, 180.0f);
                if (auto* d = world.FindEntity(did))
                {
                    d->Combat.MaxHP = 5000.0f;
                    d->Combat.CurrentHP = 5000.0f;
                    d->EnemyAI.CanAttack = m_decoyCanAttack;
                    d->EnemyAI.MoveSpeed = m_decoyCanAttack ? decoyArch->MoveSpeed : 0.0f;
                    d->EnemyAI.CooldownTimer = 0.8f;
                }
            }
            else
            {
                did = world.CreateEntity(decoyName);
                if (auto* d = world.FindEntity(did))
                {
                    d->Transform.Position = pos;
                    d->Transform.RotationEuler = { 0.0f, DirectX::XMConvertToRadians(180.0f), 0.0f };
                    d->Transform.Dirty = true;
                    d->MeshRenderer.Enabled = true;
                    d->MeshRenderer.MeshAssetPath = decoyModel;
                    d->Animator.Enabled = true;
                    d->Animator.ActiveClipName = isGLTF ? "Idle" : "Player_Idle";
                    d->Combat.Enabled = true;
                    d->Combat.Team = Engine::Scene::CombatTeam::Enemy;
                    d->Combat.MaxHP = 5000.0f;
                    d->Combat.CurrentHP = 5000.0f;
                    d->Combat.HurtBoxRadius = 0.65f;
                    d->Combat.HurtBoxHeight = 1.85f;
                    d->EnemyAI.Enabled = true;
                    d->EnemyAI.CanAttack = m_decoyCanAttack;
                    d->EnemyAI.MoveSpeed = m_decoyCanAttack ? 2.4f : 0.0f;
                    d->EnemyAI.CooldownTimer = 0.8f;
                }
            }

            decoySystem.RegisterDecoy(
                did,
                pos,
                static_cast<Game::DecoyMovePattern>(m_decoyMovePattern),
                m_decoyImmortal,
                5000.0f);
        }

        world.UpdateTransforms();
        m_statusMessage = "Player Lab ready [" +
            StripPrefixCaseInsensitive(m_selectedPlayerModelPath, "Assets/Art/Characters/Player/") + "] vs " +
            std::to_string(m_decoyCount) + " decoy(s).";
        ENGINE_LOG_INFO("TestLab", m_statusMessage);
    }

    void TestLabWindow::LaunchEnemyModelLab(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem,
        Engine::Scene::EntityId& outSelectedEntity)
    {
        if (!m_assetsScanned || ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
        }
        if (m_enterPlayCb) m_enterPlayCb(false, false);
        BuildBaseLabScene(world, camera, decoySystem);

        // Spawn the selected real game Player target (close enough to observe Omen -> Attack immediately)
        SpawnSelectedLabPlayer(characterLibrary, actionLibrary, world, { 0.0f, 0.0f, -2.6f }, 500.0f);

        const bool useRawModel = !m_selectedEnemyRawModelPath.empty();
        std::string modelPath;
        std::string label;

        if (useRawModel)
        {
            modelPath = m_selectedEnemyRawModelPath;
            label = std::filesystem::path(modelPath).stem().string();

            const auto* arch = characterLibrary.FindByModelPath(modelPath);
            const auto* set = actionLibrary.FindActionSetByModelPath(modelPath);
            const std::string defaultClip = (set && !set->Actions.empty()) ? set->Actions.front().ClipName : "Idle";

            Engine::Scene::EntityId eid{};
            if (arch)
            {
                eid = Game::CharacterBase::SpawnCharacter(
                    world, *arch, "LabEnemy_" + arch->CharacterId, { 0.0f, 0.0f, 1.5f }, 180.0f);
                if (auto* e = world.FindEntity(eid))
                {
                    e->Animator.ActiveClipName = defaultClip;
                    e->Combat.MaxHP = 500.0f;
                    e->Combat.CurrentHP = 500.0f;
                    e->EnemyAI.CanAttack = true;
                }
            }
            else
            {
                eid = world.CreateEntity("LabEnemy_" + label);
                if (auto* e = world.FindEntity(eid))
                {
                    e->Transform.Position = { 0.0f, 0.0f, 1.5f };
                    e->Transform.RotationEuler = { 0.0f, DirectX::XMConvertToRadians(180.0f), 0.0f };
                    e->Transform.Dirty = true;
                    e->MeshRenderer.Enabled = true;
                    e->MeshRenderer.MeshAssetPath = modelPath;
                    e->Animator.Enabled = true;
                    e->Animator.ActiveClipName = defaultClip;
                    e->Combat.Enabled = true;
                    e->Combat.Team = Engine::Scene::CombatTeam::Enemy;
                    e->Combat.MaxHP = 500.0f;
                    e->Combat.CurrentHP = 500.0f;
                    e->Combat.HurtBoxRadius = 0.70f;
                    e->Combat.HurtBoxHeight = 1.90f;
                    e->EnemyAI.Enabled = true;
                    e->EnemyAI.CanAttack = (set != nullptr);
                    e->EnemyAI.MoveSpeed = 2.6f;
                    if (set) e->EnemyAI.ActionSetId = set->CharacterId;
                }
            }
            outSelectedEntity = eid;
        }
        else
        {
            const auto* set = actionLibrary.FindActionSet(m_selectedEnemyCharId);
            modelPath = set ? set->ModelAssetPath : "Assets/Art/Characters/Enemies/Cat/Cat.gltf";
            const std::string defaultClip = (set && !set->Actions.empty()) ? set->Actions.front().ClipName : "Attack_1";
            label = m_selectedEnemyCharId;

            Engine::Scene::EntityId eid{};
            if (const auto* enemyArch = characterLibrary.FindById(m_selectedEnemyCharId))
            {
                eid = Game::CharacterBase::SpawnCharacter(
                    world, *enemyArch, "LabEnemy_" + m_selectedEnemyCharId, { 0.0f, 0.0f, 1.5f }, 180.0f);
                if (auto* e = world.FindEntity(eid))
                {
                    e->Animator.ActiveClipName = defaultClip;
                    e->Combat.MaxHP = 500.0f;
                    e->Combat.CurrentHP = 500.0f;
                    e->EnemyAI.CanAttack = true;
                }
            }
            else
            {
                eid = world.CreateEntity("LabEnemy_" + m_selectedEnemyCharId);
                if (auto* e = world.FindEntity(eid))
                {
                    e->Transform.Position = { 0.0f, 0.0f, 1.5f };
                    e->Transform.RotationEuler = { 0.0f, DirectX::XMConvertToRadians(180.0f), 0.0f };
                    e->Transform.Dirty = true;
                    e->MeshRenderer.Enabled = true;
                    e->MeshRenderer.MeshAssetPath = modelPath;
                    e->Animator.Enabled = true;
                    e->Animator.ActiveClipName = defaultClip;
                    e->Combat.Enabled = true;
                    e->Combat.Team = Engine::Scene::CombatTeam::Enemy;
                    e->Combat.MaxHP = 500.0f;
                    e->Combat.CurrentHP = 500.0f;
                    e->Combat.HurtBoxRadius = 0.70f;
                    e->Combat.HurtBoxHeight = 1.90f;
                    e->EnemyAI.Enabled = true;
                    e->EnemyAI.CanAttack = true;
                    e->EnemyAI.MoveSpeed = 2.6f;
                    e->EnemyAI.ActionSetId = m_selectedEnemyCharId;
                }
            }
            outSelectedEntity = eid;
        }

        camera.LookAt({ 3.8f, 2.8f, -4.5f }, { 0.0f, 1.1f, 1.0f });
        world.UpdateTransforms();
        m_statusMessage = "Enemy Model Lab loaded: " + label + " (" + modelPath + ")";
        ENGINE_LOG_INFO("TestLab", m_statusMessage);
    }

    void TestLabWindow::LaunchVisualShowcaseLab(
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem,
        Engine::Scene::EntityId& outSelectedEntity)
    {
        if (!m_assetsScanned || ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
        }
        if (m_enterPlayCb) m_enterPlayCb(false, false);
        BuildBaseLabScene(world, camera, decoySystem);

        const std::string modelPath = !m_selectedShowcasePath.empty()
            ? m_selectedShowcasePath
            : "Assets/Art/Characters/Enemies/Cat/Cat.gltf";

        // Center Showcase Pedestal
        {
            const auto id = world.CreateEntity("ShowcasePlinth");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, -0.10f, 0.0f };
                rec->Transform.Scale = { 3.2f, 0.2f, 3.2f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = "Primitive:Cube";
                rec->MeshRenderer.BaseColor = { 0.30f, 0.34f, 0.42f, 1.0f };
            }
        }

        // Showcase Model (attach weapon automatically when matching a CharacterArchetype)
        if (const auto* arch = characterLibrary.FindByModelPath(modelPath))
        {
            const auto id = Game::CharacterBase::SpawnCharacter(
                world, *arch, "ShowcaseModel", { 0.0f, 0.0f, 0.0f }, 0.0f);
            if (auto* rec = world.FindEntity(id))
            {
                rec->Combat.Enabled = false;
                rec->EnemyAI.Enabled = false;
                rec->Animator.ActiveClipName = arch->Clips.Idle.empty() ? "Idle" : arch->Clips.Idle;
            }
            outSelectedEntity = id;
        }
        else
        {
            const auto id = world.CreateEntity("ShowcaseModel");
            if (auto* rec = world.FindEntity(id))
            {
                rec->Transform.Position = { 0.0f, 0.0f, 0.0f };
                rec->Transform.Dirty = true;
                rec->MeshRenderer.Enabled = true;
                rec->MeshRenderer.MeshAssetPath = modelPath;
                rec->Animator.Enabled = true;
                rec->Animator.ActiveClipName = "Idle";
                outSelectedEntity = id;
            }
        }

        camera.LookAt({ 0.0f, 2.0f, -4.8f }, { 0.0f, 1.0f, 0.0f });
        world.UpdateTransforms();
        m_statusMessage = "Visual Showcase Lab loaded: " + modelPath;
    }

    void TestLabWindow::LaunchLabForCharacter(
        const std::string& characterId,
        const Game::CharacterLibrary& characterLibrary,
        Engine::Serialization::ActionLibrary& actionLibrary,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Game::TrainingDecoySystem& decoySystem,
        Engine::Scene::EntityId& outSelectedEntity)
    {
        if (!m_assetsScanned || ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
        }

        if (characterId == "Player" || characterId.rfind("Player_", 0) == 0)
        {
            if (const auto* arch = characterLibrary.FindById(characterId); arch && !arch->ModelAssetPath.empty())
            {
                m_selectedPlayerModelPath = NormalizeSlashes(arch->ModelAssetPath);
            }
            LaunchPlayerCombatLab(characterLibrary, actionLibrary, world, camera, decoySystem, outSelectedEntity);
        }
        else
        {
            m_selectedEnemyCharId = characterId;
            m_selectedEnemyRawModelPath.clear();
            LaunchEnemyModelLab(characterLibrary, actionLibrary, world, camera, decoySystem, outSelectedEntity);
        }
    }

    void TestLabWindow::Draw(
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
        Engine::Scene::EntityId& inOutSelectedEntity)
    {
        if (!m_assetsScanned || ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
        }

        if (m_inTestLab != m_wasInTestLabNav)
        {
            m_wasInTestLabNav = m_inTestLab;
            auto& nav = Engine::AI::NavigationSystem::Instance();
            if (m_inTestLab)
            {
                world.UpdateTransforms();
                nav.BakeAsync(world, renderPipeline.GetMeshLibrary());
            }
            else
            {
                const std::filesystem::path navCache("Assets/Data/Scenes/DefaultScene.navmesh");
                if (!std::filesystem::exists(navCache) || !nav.LoadNavMesh(navCache))
                {
                    world.UpdateTransforms();
                    nav.BakeAsync(world, renderPipeline.GetMeshLibrary());
                }
            }
        }

        // Auto-rotate showcase turntable if active
        if (m_inTestLab && !isPlayMode && m_autoRotateShowcase)
        {
            if (auto* showcase = world.FindEntityByName("ShowcaseModel"))
            {
                showcase->Transform.RotationEuler.Y += DirectX::XMConvertToRadians(m_showcaseRotateSpeed) * deltaTimeSec;
                showcase->Transform.Dirty = true;
            }
        }

        if (!ImGui::Begin(WinId::TestLab))
        {
            ImGui::End();
            return;
        }

        // Top Banner: Test Lab Status + Return to Main Scene
        if (m_inTestLab)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.32f, 0.16f, 1.0f));
            if (ImGui::Button("<< メインシーンに戻る", ImVec2(-1.0f, 28.0f)))
            {
                ReturnToMainScene(world, camera, decoySystem, inOutSelectedEntity);
            }
            ImGui::PopStyleColor();

            // 1-Click Studio Brightness Preset (Dark / Neutral / Bright)
            ImGui::TextDisabled("スタジオ背景:");
            ImGui::SameLine();
            static constexpr const char* kThemeLabels[3] = { "暗(見やすい)", "標準", "明" };
            for (int t = 0; t < 3; ++t)
            {
                if (t > 0) ImGui::SameLine(0.0f, 4.0f);
                const bool active = (m_studioThemeIdx == t);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.84f, 1.0f));
                if (ImGui::SmallButton(kThemeLabels[t]))
                {
                    m_studioThemeIdx = t;
                    ApplyLabLightingTheme(world);
                }
                if (active) ImGui::PopStyleColor();
            }
        }
        else
        {
            ImGui::TextDisabled("現在メインシーン編集中。実験室を起動してもメインシーンは安全に保護されます。");
        }

        // Dynamic folder scan bar (picks up newly added glTF/glb models under Assets/Art/Characters & Weapons instantly)
        if (ImGui::SmallButton("モデル再スキャン"))
        {
            RefreshDiscoveredAssets(characterLibrary, actionLibrary);
            m_statusMessage = "Assets/Art/Characters を再スキャンしました (" +
                std::to_string(m_playerModels.size()) + "P / " +
                std::to_string(m_enemyModels.size()) + "E / " +
                std::to_string(m_weaponModels.size()) + "W)";
        }
        ImGui::SameLine();
        ImGui::TextDisabled(
            "検出: P=%d / E=%d / W=%d",
            static_cast<int>(m_playerModels.size()),
            static_cast<int>(m_enemyModels.size()),
            static_cast<int>(m_weaponModels.size()));

        // PIE Inspection Bar (Pause / 1F Step / Eject Free Cam)
        if (isPlayMode)
        {
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.45f, 0.88f, 1.0f, 1.0f), "フレーム検証ツール (プレイ中):");
            if (ImGui::Button(inOutPaused ? "再開 (F5)" : "一時停止 (F5)"))
            {
                inOutPaused = !inOutPaused;
            }
            ImGui::SameLine();
            if (ImGui::Button("1F送り (F6)"))
            {
                inOutPaused = true;
                outStepOneFrame = true;
            }
            ImGui::SameLine();
            if (ImGui::Button(inOutEjectCamera ? "ゲーム視点 (F7)" : "自由視点 (F7)"))
            {
                inOutEjectCamera = !inOutEjectCamera;
            }
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.24f, 0.20f, 1.0f));
            if (ImGui::Button("敵に今すぐ攻撃させる (前兆→攻撃)", ImVec2(-1.0f, 0.0f)))
            {
                Engine::Scene::EntityRecord* targetEnemy = nullptr;
                if (inOutSelectedEntity.IsValid())
                {
                    if (auto* sel = world.FindEntity(inOutSelectedEntity); sel && sel->Active && sel->EnemyAI.Enabled && !sel->Combat.IsDead)
                    {
                        targetEnemy = sel;
                    }
                }
                if (!targetEnemy)
                {
                    for (auto& ent : world.GetEntities())
                    {
                        if (ent.Active && ent.EnemyAI.Enabled && !ent.Combat.IsDead)
                        {
                            targetEnemy = &ent;
                            break;
                        }
                    }
                }
                if (targetEnemy)
                {
                    targetEnemy->EnemyAI.CanAttack = true;
                    targetEnemy->EnemyAI.CooldownTimer = 0.0f;
                    targetEnemy->EnemyAI.IsHitReacting = false;
                    targetEnemy->EnemyAI.ForceAttackNow = true;
                    m_statusMessage = targetEnemy->Name + " に前兆(Omen)→攻撃を即実行させました！";
                }
            }
            ImGui::PopStyleColor();

            // Live Enemy Telegraph / Attack Phase Monitor
            for (const auto& ent : world.GetEntities())
            {
                if (!ent.Active || !ent.EnemyAI.Enabled || ent.Combat.IsDead) continue;
                const char* phaseLabel = "待機";
                ImVec4 barCol(0.32f, 0.42f, 0.56f, 1.0f);
                if (ent.EnemyAI.CurrentAttackPhase == 1)
                {
                    phaseLabel = ent.EnemyAI.CurrentAttackUnblockable ? "!! 前兆 (ガード不能 Omen) !!" : "前兆 (Omen)";
                    barCol = ent.EnemyAI.CurrentAttackUnblockable
                        ? ImVec4(1.0f, 0.14f, 0.34f, 1.0f)
                        : ImVec4(1.0f, 0.72f, 0.12f, 1.0f);
                }
                else if (ent.EnemyAI.CurrentAttackPhase == 2)
                {
                    phaseLabel = "攻撃判定 (Active)";
                    barCol = ImVec4(1.0f, 0.28f, 0.14f, 1.0f);
                }
                else if (ent.EnemyAI.CurrentAttackPhase == 3)
                {
                    phaseLabel = "後隙 (Rear_Gap)";
                    barCol = ImVec4(0.28f, 0.65f, 0.96f, 1.0f);
                }
                ImGui::TextColored(barCol, "%s : %s", ent.Name.c_str(), phaseLabel);
                ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barCol);
                ImGui::ProgressBar(ent.EnemyAI.CurrentPhaseRatio, ImVec2(-1.0f, 10.0f), "");
                ImGui::PopStyleColor();
                break;
            }
        }

        if (!m_statusMessage.empty())
        {
            ImGui::TextColored(ImVec4(0.45f, 0.95f, 0.55f, 1.0f), "%s", m_statusMessage.c_str());
        }

        ImGui::Separator();

        if (ImGui::BeginTabBar("##TestLabTabs"))
        {
            if (ImGui::BeginTabItem("プレイヤー戦闘"))
            {
                // Player model selector (auto-scanned from Assets/Art/Characters/Player/**)
                std::string curPlayerLabel = m_selectedPlayerModelPath.empty()
                    ? "(デフォルト Player)"
                    : StripPrefixCaseInsensitive(m_selectedPlayerModelPath, "Assets/Art/Characters/Player/");
                if (ImGui::BeginCombo("プレイヤーモデル", curPlayerLabel.c_str()))
                {
                    for (const auto& entry : m_playerModels)
                    {
                        std::string itemLabel = entry.DisplayLabel;
                        if (!entry.MatchedCharId.empty())
                        {
                            itemLabel += " [" + entry.MatchedCharId + "]";
                        }
                        else
                        {
                            itemLabel += " [新規.gltf]";
                        }
                        const bool sel = (entry.RelativePath == m_selectedPlayerModelPath);
                        if (ImGui::Selectable(itemLabel.c_str(), sel))
                        {
                            m_selectedPlayerModelPath = entry.RelativePath;
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                // Weapon model selector (Auto / None / any glTF under Assets/Art/Weapons/**)
                std::string curWeaponLabel = "自動 (character.json)";
                if (m_selectedWeaponMode == 1) curWeaponLabel = "武器なし";
                else if (m_selectedWeaponMode >= 2 && static_cast<std::size_t>(m_selectedWeaponMode - 2) < m_weaponModels.size())
                {
                    curWeaponLabel = m_weaponModels[static_cast<std::size_t>(m_selectedWeaponMode - 2)].DisplayLabel;
                }
                if (ImGui::BeginCombo("装備武器", curWeaponLabel.c_str()))
                {
                    if (ImGui::Selectable("自動 (character.json)", m_selectedWeaponMode == 0)) m_selectedWeaponMode = 0;
                    if (ImGui::Selectable("武器なし", m_selectedWeaponMode == 1)) m_selectedWeaponMode = 1;
                    for (std::size_t wi = 0; wi < m_weaponModels.size(); ++wi)
                    {
                        const int mode = static_cast<int>(wi) + 2;
                        const bool sel = (m_selectedWeaponMode == mode);
                        if (ImGui::Selectable(m_weaponModels[wi].DisplayLabel.c_str(), sel))
                        {
                            m_selectedWeaponMode = mode;
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                ImGui::SliderInt("ダミー数", &m_decoyCount, 1, 3);

                // Dynamic decoy model selector (Primitive dummy + all enemy models under Assets/Art/Characters)
                std::string curDecoyLabel = m_selectedDecoyModelPath.empty()
                    ? "簡易ダミー (軽量)"
                    : StripPrefixCaseInsensitive(
                        StripPrefixCaseInsensitive(m_selectedDecoyModelPath, "Assets/Art/Characters/Enemies/"),
                        "Assets/Art/Characters/");
                if (ImGui::BeginCombo("ダミーモデル", curDecoyLabel.c_str()))
                {
                    if (ImGui::Selectable("簡易ダミー (軽量)", m_selectedDecoyModelPath.empty()))
                    {
                        m_selectedDecoyModelPath.clear();
                    }
                    for (const auto& entry : m_enemyModels)
                    {
                        std::string itemLabel = entry.DisplayLabel;
                        if (!entry.MatchedCharId.empty()) itemLabel += " [" + entry.MatchedCharId + "]";
                        else itemLabel += " [新規.gltf]";
                        const bool sel = (entry.RelativePath == m_selectedDecoyModelPath);
                        if (ImGui::Selectable(itemLabel.c_str(), sel))
                        {
                            m_selectedDecoyModelPath = entry.RelativePath;
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                ImGui::Combo("移動パターン", &m_decoyMovePattern, kMovePatternLabels, IM_ARRAYSIZE(kMovePatternLabels));
                ImGui::Checkbox("不死身ダミー (HP自動回復)", &m_decoyImmortal);
                if (ImGui::Checkbox("ダミーが攻撃してくる (前兆・回避テスト)", &m_decoyCanAttack))
                {
                    for (auto& ent : world.GetEntities())
                    {
                        if (ent.Active && ent.EnemyAI.Enabled && ent.Name.rfind("LabDecoy_", 0) == 0)
                        {
                            ent.EnemyAI.CanAttack = m_decoyCanAttack;
                            ent.EnemyAI.MoveSpeed = m_decoyCanAttack ? 2.6f : 0.0f;
                            if (m_decoyCanAttack) ent.EnemyAI.CooldownTimer = 0.6f;
                        }
                    }
                }

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.28f, 1.0f));
                if (ImGui::Button("▶ プレイヤー実験室を起動", ImVec2(-1.0f, 32.0f)))
                {
                    LaunchPlayerCombatLab(characterLibrary, actionLibrary, world, camera, decoySystem, inOutSelectedEntity);
                }
                ImGui::PopStyleColor();

                if (decoySystem.HasDecoys())
                {
                    ImGui::Separator();
                    ImGui::Text("最終ヒット : %.0f DMG", decoySystem.GetLastHitDamage());
                    ImGui::Text("累計ダメージ: %.0f DMG", decoySystem.GetTotalDamageDealt());
                    ImGui::Text("推定 DPS   : %.1f / 秒", decoySystem.GetEstimatedDPS());
                    if (ImGui::SmallButton("ダメージ計測をリセット"))
                    {
                        decoySystem.ResetMetrics();
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("敵モデル検証"))
            {
                const auto charIds = actionLibrary.GetCharacterIds();
                std::string curEnemyLabel = m_selectedEnemyRawModelPath.empty()
                    ? m_selectedEnemyCharId
                    : ("[ファイル] " + StripPrefixCaseInsensitive(
                        StripPrefixCaseInsensitive(m_selectedEnemyRawModelPath, "Assets/Art/Characters/Enemies/"),
                        "Assets/Art/Characters/"));

                if (ImGui::BeginCombo("敵キャラクター / モデル", curEnemyLabel.c_str()))
                {
                    ImGui::TextDisabled("--- 登録済み (.actions.json) ---");
                    for (const auto& cid : charIds)
                    {
                        if (cid == "Player" || cid.rfind("Player_", 0) == 0) continue;
                        const bool sel = m_selectedEnemyRawModelPath.empty() && (cid == m_selectedEnemyCharId);
                        if (ImGui::Selectable(cid.c_str(), sel))
                        {
                            m_selectedEnemyCharId = cid;
                            m_selectedEnemyRawModelPath.clear();
                        }
                        if (sel) ImGui::SetItemDefaultFocus();
                    }

                    if (!m_enemyModels.empty())
                    {
                        ImGui::Separator();
                        ImGui::TextDisabled("--- Assets/Art/Characters (.gltf/.glb) ---");
                        for (const auto& entry : m_enemyModels)
                        {
                            std::string itemLabel = entry.DisplayLabel;
                            if (!entry.MatchedCharId.empty()) itemLabel += " [" + entry.MatchedCharId + "]";
                            else itemLabel += " [未登録.gltf]";
                            const bool sel = (m_selectedEnemyRawModelPath == entry.RelativePath);
                            if (ImGui::Selectable(itemLabel.c_str(), sel))
                            {
                                m_selectedEnemyRawModelPath = entry.RelativePath;
                                if (!entry.MatchedCharId.empty())
                                {
                                    m_selectedEnemyCharId = entry.MatchedCharId;
                                }
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.42f, 0.14f, 1.0f));
                if (ImGui::Button("▶ 敵モデル実験室を起動 (.gltf)", ImVec2(-1.0f, 32.0f)))
                {
                    LaunchEnemyModelLab(characterLibrary, actionLibrary, world, camera, decoySystem, inOutSelectedEntity);
                }
                ImGui::PopStyleColor();
                ImGui::TextWrapped("Assets/Art/Characters 配下に .gltf/.glb を追加して「モデル再スキャン」を押すだけで即ラボ検証できます。");
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("モデル＆ライト"))
            {
                std::string curShowLabel = m_selectedShowcasePath.empty()
                    ? "(モデル未選択)"
                    : StripPrefixCaseInsensitive(m_selectedShowcasePath, "Assets/Art/");

                if (ImGui::BeginCombo("表示モデル", curShowLabel.c_str()))
                {
                    if (!m_playerModels.empty())
                    {
                        ImGui::TextDisabled("--- Player モデル ---");
                        for (const auto& entry : m_playerModels)
                        {
                            const bool sel = (m_selectedShowcasePath == entry.RelativePath);
                            if (ImGui::Selectable(entry.DisplayLabel.c_str(), sel))
                            {
                                m_selectedShowcasePath = entry.RelativePath;
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                    }
                    if (!m_enemyModels.empty())
                    {
                        ImGui::Separator();
                        ImGui::TextDisabled("--- Enemy / その他キャラクター ---");
                        for (const auto& entry : m_enemyModels)
                        {
                            const bool sel = (m_selectedShowcasePath == entry.RelativePath);
                            if (ImGui::Selectable(entry.DisplayLabel.c_str(), sel))
                            {
                                m_selectedShowcasePath = entry.RelativePath;
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                    }
                    if (!m_weaponModels.empty())
                    {
                        ImGui::Separator();
                        ImGui::TextDisabled("--- Weapons ---");
                        for (const auto& entry : m_weaponModels)
                        {
                            const bool sel = (m_selectedShowcasePath == entry.RelativePath);
                            if (ImGui::Selectable(entry.DisplayLabel.c_str(), sel))
                            {
                                m_selectedShowcasePath = entry.RelativePath;
                            }
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                if (ImGui::Button("▶ ターンテーブルを起動", ImVec2(-1.0f, 30.0f)))
                {
                    LaunchVisualShowcaseLab(characterLibrary, actionLibrary, world, camera, decoySystem, inOutSelectedEntity);
                }

                ImGui::Checkbox("モデルを自動回転", &m_autoRotateShowcase);
                ImGui::SliderFloat("回転速度 (度/秒)", &m_showcaseRotateSpeed, -180.0f, 180.0f);

                bool lightChanged = false;
                lightChanged |= ImGui::SliderFloat("ライト水平角 (Yaw)", &m_lightYawDeg, -180.0f, 180.0f);
                lightChanged |= ImGui::SliderFloat("ライト仰角 (Pitch)", &m_lightPitchDeg, 5.0f, 85.0f);
                if (lightChanged)
                {
                    if (auto* lt = world.FindEntityByName("LabKeyLight"))
                    {
                        lt->Transform.RotationEuler = {
                            DirectX::XMConvertToRadians(m_lightPitchDeg),
                            DirectX::XMConvertToRadians(m_lightYawDeg),
                            0.0f
                        };
                        lt->Transform.Dirty = true;
                    }
                }
                if (ImGui::Button("斬撃スパークVFXをテスト再生"))
                {
                    renderPipeline.GetParticlePass().SpawnEffect("Assets/VFX/SlashSpark.json", { 0.0f, 1.2f, 0.0f });
                }
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        ImGui::End();
    }
} // namespace Editor

#endif // WITH_EDITOR
