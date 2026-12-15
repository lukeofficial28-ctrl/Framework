#pragma once

#include "Application/Scripts/Character/Enemies/EnemyRuntimeState.h"
#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Rendering/VFXPassSet.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Engine/Data/GameConfigManager.h"

namespace Game
{
    struct FormationBossUpdateParams
    {
        Engine::Scene::EntityRecord& Enemy;
        EnemyRuntimeState& RuntimeState;
        Engine::Scene::EntityRecord& Player;
        Engine::f32 DeltaTimeSec = 0.0f;
        Engine::f32 BattleElapsedSec = 0.0f;
        Engine::Scene::World& World;
        Engine::Rendering::SceneCamera& Camera;
        Engine::Rendering::VFXPassSet VfxPasses{};
        Engine::Audio::AudioManager& Audio;
        const Engine::Serialization::ActionLibrary& Actions;
        CombatSystem& Combat;
        BattleRecordSystem* BattleRecord = nullptr;
        Engine::u32& ActiveAttackerTokens;
        Engine::u32 MaxSimultaneousAttackers = 2;
        bool ShowDebugHitBoxes = false;
    };
    // Data-driven controller for hovering / particle-formation enemies & bosses
    // (shield-break fall-down, exposed weakpoint, multi-shape formation attacks, and orbital cube swarm visuals).
    class FormationBossController final
    {
    public:
        void BindConfig(const Engine::Serialization::CombatConfig* config) noexcept { m_config = config; }
        void BindVfxPasses(const Engine::Rendering::VFXPassSet& passes) noexcept
        {
            m_formationPass = passes.ParticleFormation;
            m_fissurePass = passes.GroundFissure;
            m_arcBoltPass = passes.ArcBolt;
            m_holoRingPass = passes.HoloRing;
        }

        void OnShieldBroken(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::Rendering::SceneCamera& camera);

        void OnDefeated(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::Rendering::SceneCamera& camera);

        bool Update(const FormationBossUpdateParams& params);

    private:
        [[nodiscard]] const Engine::Serialization::CombatConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::CombatConfig kDefault{};
            return m_config ? *m_config : kDefault;
        }

        void UpdateEnrageAndBodyPhysics(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::f32 dt,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager,
            CombatSystem& combatSystem);

        bool UpdateFormationAttack(
            Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::Scene::EntityRecord& player,
            Engine::f32 dt,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::DebugPass& DebugPass,
            Engine::Audio::AudioManager& audioManager,
            CombatSystem& combatSystem,
            BattleRecordSystem* battleRecord,
            bool showDebugHitBoxes);

        void SubmitFormationVisuals(
            const Engine::Scene::EntityRecord& enemy,
            EnemyRuntimeState& rtState,
            Engine::f32 dt,
            bool isActivelyAttackingNow);

        void EmitGroundSlamImpactVfx(
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Rendering::SceneCamera& camera,
            const System::Math::Vector3& corePos,
            const System::Math::Vector3& groundImpactPos,
            Engine::f32 craterRadius,
            Engine::u32 rayCount,
            const Engine::Serialization::ShakePreset& shake) const;

        const Engine::Serialization::CombatConfig* m_config = nullptr;
        Engine::Rendering::ParticleFormationPass* m_formationPass = nullptr;
        Engine::Rendering::GroundFissurePass* m_fissurePass = nullptr;
        Engine::Rendering::ArcBoltPass* m_arcBoltPass = nullptr;
        Engine::Rendering::HoloRingPass* m_holoRingPass = nullptr;
    };
} // namespace Game
