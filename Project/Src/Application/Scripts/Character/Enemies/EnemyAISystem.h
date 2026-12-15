#pragma once

#include "Engine/AI/StateTree/StateTreeAsset.h"
#include "Application/Scripts/Character/Enemies/EnemyBase.h"
#include "Application/Scripts/Character/Enemies/EnemyRuntimeState.h"
#include "Application/Scripts/Character/Enemies/FormationBossController.h"
#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Engine/Animation/Skeleton.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Rendering/VFXPassSet.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Engine/Data/GameConfigManager.h"
#include "Engine/Data/MasterDataManager.h"

#include <string>
#include <unordered_map>

namespace Game
{
    struct EnemyAIUpdateParams
    {
        Engine::f32 DeltaTimeSec = 0.0f;
        Engine::Scene::World& World;
        Engine::Rendering::MeshLibrary& Meshes;
        Engine::Rendering::SceneCamera& Camera;
        Engine::Rendering::VFXPassSet VfxPasses{};
        Engine::Audio::AudioManager& Audio;
        const Engine::Serialization::ActionLibrary& Actions;
        CombatSystem& Combat;
        const Engine::Animation::AnimationClipTimeline* LiveEditorTimeline = nullptr;
        bool ShowDebugHitBoxes = false;
        BattleRecordSystem* BattleRecord = nullptr;
    };
    // Dedicated Enemy AI System owning all enemy behavior, NavMesh pathfinding,
    // Boss Roar / Enrage / Telegraph / Poise recovery, Action picking, and FormationBoss dispatch.
    class EnemyAISystem final : public ICombatEnemyHooks
    {
    public:
        EnemyAISystem();

        void BindConfig(const Engine::Serialization::CombatConfig* config) noexcept
        {
            m_config = config;
            m_formationController.BindConfig(config);
        }

        void InitializeStateTrees(const std::filesystem::path& projectRoot)
        {
            m_stateTreeLibrary.Initialize(projectRoot);
        }
        [[nodiscard]] Engine::AI::StateTreeLibrary& GetStateTreeLibrary() noexcept { return m_stateTreeLibrary; }
        [[nodiscard]] const Engine::AI::StateTreeLibrary& GetStateTreeLibrary() const noexcept { return m_stateTreeLibrary; }

        // Test Selected Enemy support: when valid, ONLY this enemy executes StateTree/AI logic.
        void SetIsolatedTestEnemy(Engine::Scene::EntityId enemyId) noexcept { m_isolatedTestEnemyId = enemyId; }
        void ClearIsolatedTestEnemy() noexcept { m_isolatedTestEnemyId = {}; }
        [[nodiscard]] Engine::Scene::EntityId GetIsolatedTestEnemy() const noexcept { return m_isolatedTestEnemyId; }

        // Entry point called by StateTree PlayMontageAndWaitTask to drive telegraph glow & lunge tracking.
        void DriveAttackTelegraphForStateTree(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            const Engine::Rendering::GPUMesh& enemyMesh,
            const Engine::Scene::EntityRecord& player,
            Engine::f32 dx,
            Engine::f32 dz,
            Engine::f32 aiDt,
            bool showDebugHitBoxes,
            Engine::Rendering::DebugPass& DebugPass)
        {
            UpdateAttackingTelegraph(enemy, rtState, enemyMesh, player, dx, dz, aiDt, showDebugHitBoxes, DebugPass);
        }

        void BindVfxPasses(const Engine::Rendering::VFXPassSet& passes) noexcept
        {
            m_fissurePass = passes.GroundFissure;
            m_arcBoltPass = passes.ArcBolt;
            m_holoRingPass = passes.HoloRing;
            m_formationController.BindVfxPasses(passes);
        }

        [[nodiscard]] const Engine::Serialization::CombatConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::CombatConfig kDefault{};
            return m_config ? *m_config : kDefault;
        }

        void ApplyMasterData(
            const Engine::Serialization::EnemyMasterData& warriorData,
            const Engine::Animation::AnimationClipTimeline* enemyTimeline,
            Engine::Scene::World& world);

        void Reset(Engine::Scene::World& world);

        // Returns true if any nearby enemy is in Active attack or late Windup (Just-Dodge window).
        [[nodiscard]] bool CheckJustDodgeWindow(
            const Engine::Scene::World& world,
            const System::Math::Vector3& playerPos,
            Engine::Scene::EntityId& outAttackerId) const noexcept;

        // Data-driven range- & enraged-aware attack picker shared by standard & formation enemies.
        static bool PickActionForDistance(
            const Engine::Scene::EntityRecord& enemy,
            const Engine::Rendering::GPUMesh* enemyMesh,
            const Engine::Serialization::ActionLibrary& actionLibrary,
            const Engine::Serialization::CombatConfig& combatCfg,
            const Engine::Animation::AnimationClipTimeline* liveEditorTimeline,
            Engine::f32 distToPlayer,
            const std::string& lastActionId,
            Engine::u32 seed,
            Engine::Animation::ActionAsset& outAction);

        // Updates all active enemies (Standard AI + Formation Bosses).
        // Returns true if the player was struck by an enemy this frame.
        bool Update(const EnemyAIUpdateParams& params);

        [[nodiscard]] EnemyBase* FindEnemyActor(Engine::u32 enemyGen) noexcept
        {
            const auto it = m_enemyActors.find(enemyGen);
            return (it != m_enemyActors.end()) ? &it->second : nullptr;
        }
        [[nodiscard]] const EnemyBase* FindEnemyActor(Engine::u32 enemyGen) const noexcept
        {
            const auto it = m_enemyActors.find(enemyGen);
            return (it != m_enemyActors.end()) ? &it->second : nullptr;
        }

        // ICombatEnemyHooks implementation
        [[nodiscard]] bool IsEnemyInRecovery(Engine::u32 enemyGen) const noexcept override;
        [[nodiscard]] bool IsEnemyInLockedRecovery(Engine::u32 enemyGen) const noexcept override;
        void OnEnemyInterrupted(Engine::Scene::EntityRecord& enemy) override;
        void OnEnemyShieldBroken(
            Engine::Scene::EntityRecord& enemy,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager) override;
        void OnEnemyDefeated(
            Engine::Scene::EntityRecord& enemy,
            Engine::Rendering::SceneCamera& camera) override;

    private:
        void UpdateEnrageAndPoise(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::f32 deltaTimeSec,
            Engine::f32 battleElapsedSec,
            Engine::Scene::World& world,
            CombatSystem& combatSystem);

        bool UpdateRoarSequence(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            const Engine::Rendering::GPUMesh& enemyMesh,
            const std::string& idleClipName,
            Engine::f32 dx,
            Engine::f32 dz,
            Engine::f32 deltaTimeSec,
            Engine::f32 aiDt,
            Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager);

        void ApplyTelegraphGlow(
            Engine::Scene::EntityRecord& enemy,
            Engine::f32 progress,
            bool isUnblockable,
            Engine::f32 aiDt) const noexcept;

        void UpdateAttackingTelegraph(
            Engine::Scene::EntityRecord& enemy,
            const EnemyRuntimeState& rtState,
            const Engine::Rendering::GPUMesh& enemyMesh,
            const Engine::Scene::EntityRecord& player,
            Engine::f32 dx,
            Engine::f32 dz,
            Engine::f32 aiDt,
            bool showDebugHitBoxes,
            Engine::Rendering::DebugPass& DebugPass) const;

        void UpdateAggroAndLocomotion(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            const Engine::Rendering::GPUMesh& enemyMesh,
            const Engine::Scene::EntityRecord& player,
            const std::string& idleClipName,
            const std::string& moveClipName,
            Engine::f32 dx,
            Engine::f32 dz,
            Engine::f32 dist,
            Engine::f32 aiDt,
            Engine::f32 battleElapsedSec,
            Engine::Scene::World& world,
            const Engine::Serialization::ActionLibrary& actionLibrary,
            const Engine::Animation::AnimationClipTimeline* liveEditorTimeline,
            Engine::Rendering::DebugPass& DebugPass,
            Engine::u32& activeAttackerTokens,
            Engine::u32 maxSimultaneousAttackers);

        bool AdvanceAttackStateMachine(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            const Engine::Rendering::GPUMesh& enemyMesh,
            const std::string& idleClipName,
            bool clipFinished,
            Engine::f32 aiDt,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::DebugPass& DebugPass,
            Engine::Audio::AudioManager& audioManager,
            CombatSystem& combatSystem,
            bool showDebugHitBoxes,
            BattleRecordSystem* battleRecord);

        static void MirrorPhaseToComponent(
            Engine::Scene::EntityRecord& enemy,
            const EnemyRuntimeState& rtState) noexcept;

        std::string m_enemyAttackClipName = "Enemy_Attack_01";
        Engine::Animation::AnimationClipTimeline m_enemyAttackTimeline;
        std::unordered_map<Engine::u32, EnemyRuntimeState> m_runtimeStates;
        std::unordered_map<Engine::u32, EnemyBase> m_enemyActors;
        Engine::AI::StateTreeLibrary m_stateTreeLibrary;
        Engine::Scene::EntityId m_isolatedTestEnemyId{};
        FormationBossController m_formationController;
        Engine::Rendering::GroundFissurePass* m_fissurePass = nullptr;
        Engine::Rendering::HoloRingPass* m_holoRingPass = nullptr;
        Engine::Rendering::ArcBoltPass* m_arcBoltPass = nullptr;
        Engine::f32 m_packAttackGraceTimer = 0.0f;
        bool m_wasNonBossAttacking = false;
        Engine::f32 m_twinSyncCooldownTimer = 6.5f;
        Engine::f32 m_twinRelayTimer = 0.0f;
        Engine::u32 m_twinRelayNextGen = 0;
        const Engine::Serialization::CombatConfig* m_config = nullptr;
    };
} // namespace Game
