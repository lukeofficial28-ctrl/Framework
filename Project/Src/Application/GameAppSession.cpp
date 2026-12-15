#include "Application/GameApplication.h"

#include "Engine/AI/NavigationSystem.h"
#include "System/Core/Logger.h"
#include "System/Platform/FileSystem.h"
#include "Engine/Scene/SceneSerializer.h"

#include <cmath>
#include <iterator>

namespace Game
{
    std::filesystem::path GameApplication::ResolveProjectRoot() const
    {
        std::error_code ec;

        // 1. Standalone / packaged distribution: check Assets/ next to the executable first
        wchar_t exeBuf[MAX_PATH * 4]{};
        const DWORD exeLen = ::GetModuleFileNameW(nullptr, exeBuf, static_cast<DWORD>(std::size(exeBuf)));
        std::filesystem::path exeDir;
        if (exeLen > 0 && exeLen < std::size(exeBuf))
        {
            exeDir = std::filesystem::path(exeBuf).parent_path();
            if (std::filesystem::exists(exeDir / "Assets", ec))
            {
                std::filesystem::current_path(exeDir, ec);
                return exeDir;
            }
        }

        // 2. Current working directory
        if (std::filesystem::exists("Assets", ec))
        {
            return std::filesystem::current_path(ec);
        }

        // 3. Walk up parent directories from the executable (e.g. Build/Bin/Development/Game.exe)
        if (!exeDir.empty())
        {
            std::filesystem::path cursor = exeDir;
            for (int depth = 0; depth < 6; ++depth)
            {
                const auto parent = cursor.parent_path();
                if (parent.empty() || parent == cursor)
                {
                    break;
                }
                cursor = parent;
                if (std::filesystem::exists(cursor / "Assets", ec))
                {
                    std::filesystem::current_path(cursor, ec);
                    return cursor;
                }
                if (std::filesystem::exists(cursor / "Project" / "Assets", ec))
                {
                    const auto proj = cursor / "Project";
                    std::filesystem::current_path(proj, ec);
                    return proj;
                }
            }
        }

#ifdef ENGINE_ROOT_DIR
        const std::filesystem::path configuredRoot(ENGINE_ROOT_DIR);
        if (std::filesystem::exists(configuredRoot / "Assets", ec))
        {
            std::filesystem::current_path(configuredRoot, ec);
            return configuredRoot;
        }
#endif
        return !exeDir.empty() ? exeDir : std::filesystem::current_path(ec);
    }

    void GameApplication::PopulateDefaultScene()
    {
        const auto defaultJsonPath = m_projectRoot / m_configManager.GetEngine().DefaultScenePath;
        if (std::filesystem::exists(defaultJsonPath) &&
            Engine::Serialization::SceneSerializer::LoadScene(defaultJsonPath, m_world, m_sceneCamera))
        {
            ENGINE_LOG_INFO("Scene", "Loaded default scene from JSON: " + defaultJsonPath.string());
            return;
        }

        m_world.Clear();
        const auto camId = m_world.CreateEntity("MainCamera");
        if (auto* rec = m_world.FindEntity(camId))
        {
            rec->Transform.Position = { 0.0f, 3.0f, -7.5f };
            rec->Transform.Dirty = true;
            rec->Camera.Enabled = true;
        }
        const auto floorId = m_world.CreateEntity("ArenaFloor");
        if (auto* rec = m_world.FindEntity(floorId))
        {
            rec->Transform.Scale = { 4.0f, 1.0f, 4.0f };
            rec->Transform.Dirty = true;
            rec->MeshRenderer.Enabled = true;
            rec->MeshRenderer.MeshAssetPath = "Primitive:Plane";
        }
        m_sceneCamera.LookAt({ 0.0f, 3.4f, -7.8f }, { 0.0f, 1.0f, 0.0f });
        m_world.UpdateTransforms();
    }

    void GameApplication::ApplyAllConfigs()
    {
        m_combatSystem.BindConfig(&m_configManager.GetCombat());
        m_combatSystem.BindEnemyHooks(&m_enemyAISystem);
        m_enemyAISystem.BindConfig(&m_configManager.GetCombat());
        m_player.BindConfig(&m_configManager.GetPlayer(), &m_configManager.GetCamera());
        m_battleRecord.BindConfig(&m_configManager.GetGameFlow());
        m_gameFlowSystem.BindConfig(&m_configManager.GetGameFlow(), &m_configManager.GetCamera());
        m_audio.ApplyAudioConfig(m_configManager.GetAudio());
        m_input.ApplyActionBindings(m_configManager.GetInput().ActionBindings);
        m_playerControls.ApplyToInput(m_input);
        m_player.ApplyPlayerControls(m_playerControls.Data());
        const auto& vt = m_configManager.GetVisualTheme();
        auto& pp = m_renderPipeline.GetPostProcess().GetSettings();
        pp.BloomThreshold = vt.DefaultBloomThreshold;
        pp.BloomSoftKnee = vt.DefaultBloomSoftKnee;
        pp.BloomIntensity = vt.DefaultBloomIntensity;
        pp.Exposure = vt.DefaultExposure;
    }

    void GameApplication::ApplyMasterDataToWorld()
    {
        const auto& playerData = m_masterData.GetPlayerData();
        const auto& enemyData = m_masterData.GetEnemyWarriorData();
        const auto* enemyTimeline = m_masterData.FindTimelineByPath(enemyData.AttackTimelinePath);

        m_player.ApplyMasterData(playerData, m_masterData, m_world);
        m_enemyAISystem.ApplyMasterData(enemyData, enemyTimeline, m_world);

        for (const auto& route : playerData.ComboRoutes)
        {
            if (route.StateName == "Slash01")
            {
                if (const auto* tl1 = m_masterData.FindTimelineByPath(route.TimelinePath))
                {
                    m_runtimeSlashTimeline = *tl1;
                }
            }
        }
    }

    void GameApplication::ReloadAllRuntimeData()
    {
        m_configManager.ReloadAll();
        ApplyAllConfigs();
        m_renderPipeline.GetParticlePass().ReloadAllEffects();
        m_masterData.ReloadAll();
        ApplyMasterDataToWorld();
    }

    bool GameApplication::EnsureStageLoaded(bool exStage, bool tutorialStage)
    {
        const std::string targetRel = tutorialStage
            ? std::string("Assets/Data/Stages/StageTutorial/StageTutorial.stage.json")
            : (exStage
                ? std::string("Assets/Data/Stages/StageEX/StageEX.stage.json")
                : m_configManager.GetEngine().InitialStageManifest);
        if (m_loadedStageManifestRel == targetRel && m_stageDirector.IsStageLoaded())
        {
            return true;
        }
        const std::filesystem::path manifestPath = m_projectRoot / targetRel;
        if (!std::filesystem::exists(manifestPath))
        {
            ENGINE_LOG_WARN("Stage", "Stage manifest missing: " + manifestPath.string());
            return false;
        }
        if (!m_stageDirector.LoadStage(m_projectRoot, manifestPath, m_characterLibrary, m_world, m_sceneCamera))
        {
            return false;
        }
        m_loadedStageManifestRel = targetRel;
        m_stageSnapshotWorld = m_world;
        m_stageSnapshotCamera = m_sceneCamera;
        m_hasStageSnapshot = true;
        ENGINE_LOG_INFO("Stage", "Switched active stage manifest to: " + targetRel);
        return true;
    }

    void GameApplication::ClearTransientVFXPasses()
    {
        m_renderPipeline.GetParticlePass().Clear();
        m_renderPipeline.GetTrailPass().Clear();
        m_renderPipeline.GetGhostTrailPass().Clear();
        m_renderPipeline.GetArcBoltPass().Clear();
        m_renderPipeline.GetParticleFormationPass().ClearFrame();
        m_renderPipeline.GetParticleFormationPass().ClearPersistentEffects();
        m_renderPipeline.GetGroundFissurePass().Clear();
        m_renderPipeline.GetSpatialRiftPass().Clear();
        m_renderPipeline.GetAuraShellPass().ClearFrame();
    }

    void GameApplication::BeginGameSession(bool skipIntro)
    {
        m_isPauseMenuOpen = false;
        m_isSettingsMenuOpen = false;
#if WITH_EDITOR
        m_isSingleEnemyTestMode = false;
        m_enemyAISystem.ClearIsolatedTestEnemy();
#endif
        m_choreography.ResetForSessionBegin(m_renderPipeline);

        const std::string desiredManifest = m_isTutorialSelected
            ? std::string("Assets/Data/Stages/StageTutorial/StageTutorial.stage.json")
            : (m_isExStageSelected
                ? std::string("Assets/Data/Stages/StageEX/StageEX.stage.json")
                : m_configManager.GetEngine().InitialStageManifest);
        const bool switchedStage = (m_loadedStageManifestRel != desiredManifest);
        if (switchedStage)
        {
            EnsureStageLoaded(m_isExStageSelected, m_isTutorialSelected);
        }
        else if (m_hasStageSnapshot)
        {
            m_world = m_stageSnapshotWorld;
            m_world.UpdateTransforms();
        }
        ClearTransientVFXPasses();
        m_decoySystem.Clear();
        ApplyMasterDataToWorld();
        m_combatSystem.Reset(m_world);
        m_enemyAISystem.Reset(m_world);
        Engine::AI::NavigationSystem::Instance().Initialize();
        m_battleRecord.StartBattle();
        m_player.EnterPlayMode(m_world, m_sceneCamera, skipIntro);
        if (m_stageDirector.IsStageLoaded())
        {
            m_stageDirector.ResetForPlay(m_characterLibrary, m_world, m_audio);
        }
        m_audio.SetReverbEnvironment(m_isExStageSelected
            ? Engine::Audio::ReverbEnvironment::AstralVoid
            : Engine::Audio::ReverbEnvironment::RuinedCity);
        m_audio.StartAmbientLoop(m_isExStageSelected ? "se_ambient_astral" : "se_ambient_ruins", 0.22f);
        m_audio.SetBgmDucking(false);
        m_audio.SetSlowMotionAudio(false);
        m_gameFlowSystem.SetState(GameFlowState::Playing);
    }

    void GameApplication::HandleGameFlowAction(GameFlowAction action)
    {
        switch (action)
        {
        case GameFlowAction::StartTutorial:
            m_isExStageSelected = false;
            m_isTutorialSelected = true;
            if (m_gameFlowSystem.GetState() == GameFlowState::Title)
            {
                if (!m_choreography.IsTitleWarping())
                {
                    m_isSettingsMenuOpen = false;
                    m_choreography.BeginTitleWarp();
                    m_audio.StopBGM();
                    m_audio.PlaySE("ui_start_warp", 0.84f, 1.06f);
                    ENGINE_LOG_INFO("GameFlow", "Title -> StageTutorial warp transition started.");
                }
            }
            else
            {
                BeginGameSession();
                m_audio.PlaySE("ui_start_warp", 0.78f, 1.06f);
                ENGINE_LOG_INFO("GameFlow", "Tutorial started -> Playing StageTutorial.");
            }
            break;

        case GameFlowAction::StartGame:
        {
            bool allowGameStart = m_battleRecord.IsTutorialCleared();
#if WITH_EDITOR
            if (m_editor.IsDebugForceExUnlock()) allowGameStart = true;
#endif
            if (!allowGameStart)
            {
                m_audio.PlaySE("ui_cancel", 0.75f, 0.92f);
                ENGINE_LOG_INFO("GameFlow", "GAME locked until Tutorial is cleared once.");
                break;
            }
            m_isExStageSelected = false;
            m_isTutorialSelected = false;
            if (m_gameFlowSystem.GetState() == GameFlowState::Title)
            {
                if (!m_choreography.IsTitleWarping())
                {
                    m_isSettingsMenuOpen = false;
                    m_choreography.BeginTitleWarp();
                    m_audio.StopBGM();
                    m_audio.PlaySE("ui_start_warp", 0.86f, 1.0f);
                    ENGINE_LOG_INFO("GameFlow", "Title -> Stage1 warp transition started.");
                }
            }
            else
            {
                BeginGameSession();
                m_audio.PlaySE("ui_start_warp", 0.78f, 1.0f);
                ENGINE_LOG_INFO("GameFlow", "Game started -> Playing Stage1.");
            }
            break;
        }

        case GameFlowAction::StartExGame:
            m_isExStageSelected = true;
            m_isTutorialSelected = false;
            if (m_gameFlowSystem.GetState() == GameFlowState::Title)
            {
                if (!m_choreography.IsTitleWarping())
                {
                    m_isSettingsMenuOpen = false;
                    m_choreography.BeginTitleWarp();
                    m_audio.StopBGM();
                    m_audio.PlaySE("ui_start_warp", 0.92f, 0.82f);
                    ENGINE_LOG_INFO("GameFlow", "Title -> EX Stage warp transition started.");
                }
            }
            else
            {
                BeginGameSession();
                m_audio.PlaySE("ui_start_warp", 0.85f, 0.82f);
                ENGINE_LOG_INFO("GameFlow", "EX Stage started -> Playing StageEX.");
            }
            break;

        case GameFlowAction::RetryBattle:
            BeginGameSession(/*skipIntro=*/true);
            m_audio.PlaySE("ui_start_warp", 0.78f, 1.0f);
            ENGINE_LOG_INFO("GameFlow", "Battle restarted (Fast Retry, intro skipped).");
            break;

        case GameFlowAction::ResumeGame:
            m_isPauseMenuOpen = false;
            m_isSettingsMenuOpen = false;
            break;

        case GameFlowAction::OpenSettings:
            m_isSettingsMenuOpen = true;
            break;

        case GameFlowAction::CloseSettings:
            m_isSettingsMenuOpen = false;
            m_userConfig.CaptureFromSystems(m_audio, m_renderPipeline.GetPostProcess(), m_window, m_player.GetGameCamera());
            m_userConfig.Save();
            m_playerControls.ApplyToInput(m_input);
            m_player.ApplyPlayerControls(m_playerControls.Data());
            m_playerControls.Save();
            break;

        case GameFlowAction::ReturnToTitle:
            m_isPauseMenuOpen = false;
            m_isSettingsMenuOpen = false;
            m_choreography.ResetForExitOrTitle(m_renderPipeline, false);
            ClearTransientVFXPasses();
            m_decoySystem.Clear();
            m_isExStageSelected = false;
            m_isTutorialSelected = false;
            if (m_hasStageSnapshot)
            {
                m_world = m_stageSnapshotWorld;
                m_world.UpdateTransforms();
            }
            m_player.ExitPlayMode();
            m_combatSystem.Reset(m_world);
            m_enemyAISystem.Reset(m_world);
            m_gameFlowSystem.ResetToTitle(m_sceneCamera);
            m_audio.StopAmbientLoop();
            m_audio.SetBgmDucking(false);
            m_audio.SetSlowMotionAudio(false);
            m_audio.PlayBGM("title_ambient", 0.35f);
            ENGINE_LOG_INFO("GameFlow", "Returned to Title Screen.");
            break;

        case GameFlowAction::ExitGame:
            ::PostQuitMessage(0);
            break;

        default:
            break;
        }
    }

#if WITH_EDITOR
    void GameApplication::OnPlayModeToggled(bool enterPlayMode, bool startFromTitle)
    {
        if (enterPlayMode)
        {
            m_stageSnapshotWorld = m_world;
            m_stageSnapshotCamera = m_sceneCamera;
            m_hasStageSnapshot = true;

            m_savedShowGrid = m_renderPipeline.IsGridVisible();
            m_savedShowBones = m_renderPipeline.AreBonesVisible();
            m_renderPipeline.SetShowGrid(false);
            m_renderPipeline.SetShowBones(false);

            m_isPauseMenuOpen = false;
            m_isSettingsMenuOpen = false;
            m_isSingleEnemyTestMode = false;
            m_enemyAISystem.ClearIsolatedTestEnemy();
            m_choreography.ResetForPlayModeEnter(m_renderPipeline);
            ClearTransientVFXPasses();

            ApplyMasterDataToWorld();
            m_combatSystem.Reset(m_world);
            m_enemyAISystem.Reset(m_world);
            if (startFromTitle)
            {
                m_gameFlowSystem.ResetToTitle(m_sceneCamera);
                m_audio.PlayBGM("title_ambient", 0.35f);
                ENGINE_LOG_INFO("Editor", "Entered Play Mode at Title Screen.");
            }
            else
            {
                const bool inTestLab = m_editor.IsInTestLab();
                m_battleRecord.StartBattle();
                m_gameFlowSystem.SetState(GameFlowState::Playing);
                if (inTestLab)
                {
                    m_audio.StopBGM();
                    m_player.EnterPlayMode(m_world, m_sceneCamera, /*skipIntro=*/true);
                    ENGINE_LOG_INFO("TestLab", "Entered Test Lab Play Mode.");
                }
                else
                {
                    m_player.EnterPlayMode(m_world, m_sceneCamera, /*skipIntro=*/false);
                    if (m_stageDirector.IsStageLoaded())
                    {
                        m_stageDirector.ResetForPlay(m_characterLibrary, m_world, m_audio);
                    }
                    ENGINE_LOG_INFO("Editor", "Entered Play Mode (Full Stage).");
                }
            }
        }
        else
        {
            m_isPauseMenuOpen = false;
            m_isSettingsMenuOpen = false;
            m_isSingleEnemyTestMode = false;
            m_enemyAISystem.ClearIsolatedTestEnemy();
            m_choreography.ResetForExitOrTitle(m_renderPipeline, false);
            m_renderPipeline.SetTitleCoreMode(false);
            ClearTransientVFXPasses();

            m_audio.StopAmbientLoop();
            m_audio.StopBGM();
            m_audio.SetBgmDucking(false);
            m_audio.SetSlowMotionAudio(false);
            m_player.ExitPlayMode();
            m_renderPipeline.SetShowGrid(m_savedShowGrid);
            m_renderPipeline.SetShowBones(m_savedShowBones);
            if (m_hasStageSnapshot)
            {
                m_world = m_stageSnapshotWorld;
                m_sceneCamera = m_stageSnapshotCamera;
                m_world.UpdateTransforms();
            }
            m_combatSystem.Reset(m_world);
            m_enemyAISystem.Reset(m_world);
            m_gameFlowSystem.SetState(GameFlowState::Title);
            ENGINE_LOG_INFO("Editor", "Switched to Editor Mode -> restored stage snapshot.");
        }
    }

    void GameApplication::OnTestSelectedEnemyStarted(Engine::Scene::EntityId targetEnemyId)
    {
        auto* targetEnemy = m_world.FindEntity(targetEnemyId);
        if (!targetEnemy || !targetEnemy->EnemyAI.Enabled)
        {
            return;
        }

        m_stageSnapshotWorld = m_world;
        m_stageSnapshotCamera = m_sceneCamera;
        m_hasStageSnapshot = true;

        m_savedShowGrid = m_renderPipeline.IsGridVisible();
        m_savedShowBones = m_renderPipeline.AreBonesVisible();
        m_renderPipeline.SetShowGrid(true);
        m_renderPipeline.SetShowBones(false);

        m_isPauseMenuOpen = false;
        m_isSettingsMenuOpen = false;
        m_isSingleEnemyTestMode = true;
        m_choreography.ResetForPlayModeEnter(m_renderPipeline);
        ClearTransientVFXPasses();

        m_enemyAISystem.SetIsolatedTestEnemy(targetEnemyId);
        targetEnemy = m_world.FindEntity(targetEnemyId);
        if (targetEnemy)
        {
            targetEnemy->Active = true;
            targetEnemy->Combat.ResetRuntimeState();
            targetEnemy->EnemyAI.ResetRuntimeState(0.5f);
        }

        if (auto* player = CharacterBase::FindPlayer(m_world, m_configManager.GetEngine().PlayerEntityName); player && targetEnemy)
        {
            const Engine::f32 dx = player->Transform.Position.X - targetEnemy->Transform.Position.X;
            const Engine::f32 dz = player->Transform.Position.Z - targetEnemy->Transform.Position.Z;
            const Engine::f32 distSq = dx * dx + dz * dz;
            if (distSq > 100.0f || distSq < 4.0f)
            {
                const auto fwd = targetEnemy->Transform.GetForward();
                player->Transform.Position = {
                    targetEnemy->Transform.Position.X + fwd.X * 5.5f,
                    targetEnemy->Transform.Position.Y,
                    targetEnemy->Transform.Position.Z + fwd.Z * 5.5f
                };
                player->Transform.RotationEuler.Y = std::atan2(-fwd.X, -fwd.Z);
                player->Transform.Dirty = true;
            }
            player->Active = true;
            player->Combat.ResetRuntimeState();
        }
        m_world.UpdateTransforms();

        m_combatSystem.Reset(m_world);
        m_enemyAISystem.Reset(m_world);
        m_audio.StopBGM();
        m_battleRecord.StartBattle();
        m_gameFlowSystem.SetState(GameFlowState::Playing);
        m_player.EnterPlayMode(m_world, m_sceneCamera, /*skipIntro=*/true);

        ENGINE_LOG_INFO(
            "Editor",
            "Started Test Selected Enemy mode for '" + (targetEnemy ? targetEnemy->Name : std::string("Unknown")) +
            "' (StateTree + Physics + Combat isolated).");
    }
#endif
} // namespace Game
