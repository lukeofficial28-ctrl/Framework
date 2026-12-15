#pragma once

#include "Engine/Animation/AnimationNotifySystem.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Scene/World.h"

#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace Game
{
    struct CharacterClipSet
    {
        std::string Idle = "Idle";
        std::string Walk = "Walk_F";
        std::string Run = "Run";
        std::string Dodge = "Dash_F";
        std::string Hit = "Hit";
        std::string Died = "Died";
        std::string Omen = "Omen";
        std::string RearGap = "Rear_Gap";
        std::string Roar = "Roar";
        std::string Ult = "SpecialSkill";
    };

    struct CharacterAIProfile
    {
        Engine::f32 AggroRange = 16.0f;
        Engine::f32 AttackRange = 2.6f;
        Engine::f32 PreferredDistance = 3.6f;
        Engine::f32 CirclingSpeed = 1.6f;
        Engine::f32 AttackCooldown = 2.0f;
        bool UsesCombatToken = true;
    };

    struct CharacterHoverProfile
    {
        bool HoverStationary = false;
        Engine::f32 HoverHeight = 4.2f;
        Engine::f32 HoverBobAmplitude = 0.15f;
        Engine::f32 HoverBobSpeed = 1.5f;
    };

    struct CharacterShieldProfile
    {
        Engine::f32 MaxShieldHP = 0.0f;
        Engine::f32 EnragedShieldMult = 1.15f;
        Engine::f32 FallenDurationSec = 6.5f;
        Engine::f32 FallenDamageCap = 480.0f;
        Engine::f32 WeakPointRadius = 2.6f;
        bool ExposeWeakPointOnRecovery = false;
    };

    struct CharacterParticleFormationProfile
    {
        bool Enabled = false;
        Engine::u32 ParticleCount = 1024u;
        Engine::f32 ShellRadius = 1.85f;
        Engine::f32 Ring1Radius = 4.50f;
        Engine::f32 Ring2Radius = 7.20f;
        Engine::f32 Ring3Radius = 10.50f;
        Engine::f32 RibbonMaxRadius = 12.50f;
        Engine::f32 RibbonHeight = 5.50f;
        Engine::f32 SatelliteRadius = 14.50f;
        Engine::f32 SatelliteHeight = 4.20f;
        Engine::f32 AttackAmbientRatio = 0.30f;
        Engine::f32 CoreScale = 1.10f;
        bool CubeDisintegrationOnDeath = false;
    };

    // 100% Data-driven character definition loaded from Assets/Data/Characters/*.character.json.
    // Shared by Player and all Enemies.
    struct CharacterArchetype
    {
        std::string CharacterId;
        std::string DisplayName;
        Engine::Scene::CombatTeam Team = Engine::Scene::CombatTeam::Enemy;
        std::string ModelAssetPath;
        std::string WeaponModelPath;
        std::string WeaponAttachBone = "hand_r";
        System::Math::Vector3 WeaponTrailBaseOffset{ -0.035f, 0.0f, 0.0f };
        System::Math::Vector3 WeaponTrailTipOffset{ -0.92f, -0.02f, 0.0f };
        std::string ActionSetId;

        Engine::f32 MaxHP = 150.0f;
        Engine::f32 MaxStamina = 100.0f;
        Engine::f32 BaseAttackPower = 18.0f;
        Engine::f32 MoveSpeed = 4.0f;
        Engine::f32 SprintSpeed = 6.5f;
        Engine::f32 DodgeSpeed = 15.0f;
        Engine::f32 DodgeDuration = 0.24f;
        Engine::f32 HurtBoxRadius = 0.55f;
        Engine::f32 HurtBoxHeight = 1.75f;
        Engine::f32 MaxPoise = 0.0f;
        bool IsBoss = false;
        std::string PartnerEntityName;
        Engine::f32 InitialRoarDuration = 0.0f;
        Engine::f32 EnrageRoarDuration = 0.0f;

        CharacterHoverProfile Hover;
        CharacterShieldProfile Shield;
        CharacterParticleFormationProfile ParticleFormation;
        CharacterClipSet Clips;
        CharacterAIProfile AI;
        std::vector<std::string> ComboActions;
    };

    class CharacterLibrary final
    {
    public:
        void Initialize(const std::filesystem::path& projectRoot);
        void Refresh();

        [[nodiscard]] const CharacterArchetype* FindById(const std::string& characterId) const;
        [[nodiscard]] const CharacterArchetype* FindByModelPath(const std::string& modelAssetPath) const;
        [[nodiscard]] const std::vector<CharacterArchetype>& GetAll() const noexcept { return m_archetypes; }

    private:
        bool LoadArchetypeFile(const std::filesystem::path& path, CharacterArchetype& outArch) const;

        std::filesystem::path m_charactersDir;
        std::vector<CharacterArchetype> m_archetypes;
    };

    // Unified runtime base class shared by PlayerBase and EnemyBase.
    // Encapsulates entity binding, Transform/Animator/Combat access, movement/gravity/collision,
    // damage/hit-stop/death hooks, and static character spawning & skeleton helpers.
    class CharacterBase
    {
    public:
        CharacterBase() = default;
        virtual ~CharacterBase() = default;

        void BindEntity(Engine::Scene::EntityId id) noexcept { m_entityId = id; }
        [[nodiscard]] Engine::Scene::EntityId GetEntityId() const noexcept { return m_entityId; }
        [[nodiscard]] Engine::Scene::EntityRecord* GetEntity(Engine::Scene::World& world) const noexcept { return world.FindEntity(m_entityId); }
        [[nodiscard]] const Engine::Scene::EntityRecord* GetEntity(const Engine::Scene::World& world) const noexcept { return world.FindEntity(m_entityId); }
        [[nodiscard]] bool IsAlive(const Engine::Scene::World& world) const noexcept
        {
            const auto* e = GetEntity(world);
            return e != nullptr && e->Active && e->Combat.IsAlive();
        }
        [[nodiscard]] Engine::f32 GetHealthRatio(const Engine::Scene::World& world) const noexcept
        {
            const auto* e = GetEntity(world);
            if (!e || e->Combat.MaxHP <= 0.0f) return 0.0f;
            return std::clamp(e->Combat.CurrentHP / e->Combat.MaxHP, 0.0f, 1.0f);
        }

        // Common character physics, collision, hit-stop, damage & death lifecycle hooks
        void ApplyMovement(
            const Engine::Scene::World& world,
            Engine::Scene::EntityRecord& entity,
            Engine::f32 dirX,
            Engine::f32 dirZ,
            Engine::f32 speed,
            Engine::f32 deltaTimeSec) const noexcept
        {
            MoveHorizontalWithCollision(world, entity, dirX, dirZ, speed, deltaTimeSec);
        }

        void ApplyGroundSnap(
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary,
            Engine::Scene::EntityRecord& entity,
            Engine::f32 deltaTimeSec,
            Engine::f32 stepUpHeight = 1.15f,
            Engine::f32 maxDropHeight = 3.5f) const noexcept
        {
            SnapToGround(world, meshLibrary, entity, deltaTimeSec, stepUpHeight, maxDropHeight);
        }

        virtual void OnDamaged(Engine::Scene::World& /*world*/) {}
        virtual void OnDeath(Engine::Scene::World& /*world*/) {}

        // Spawns a character entity (plus its bone-attached weapon entity if configured in JSON).
        static Engine::Scene::EntityId SpawnCharacter(
            Engine::Scene::World& world,
            const CharacterArchetype& arch,
            const std::string& entityName,
            const System::Math::Vector3& position,
            Engine::f32 yawDegrees);

        // Finds the active Player entity by CombatTeam::Player (with fallback to configured entity name).
        [[nodiscard]] static Engine::Scene::EntityRecord* FindPlayer(
            Engine::Scene::World& world,
            const std::string& preferredName = "PlayerCharacter") noexcept;
        [[nodiscard]] static const Engine::Scene::EntityRecord* FindPlayer(
            const Engine::Scene::World& world,
            const std::string& preferredName = "PlayerCharacter") noexcept;

        // Updates every bone-attached entity (e.g., Sword.gltf -> Player's hand_r bone).
        static void SyncAttachedEntities(
            Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary);

        // Snaps a character's Y coordinate smoothly onto Stage Ground / Ramp mesh colliders.
        static void SnapToGround(
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary,
            Engine::Scene::EntityRecord& entity,
            Engine::f32 deltaTimeSec,
            Engine::f32 stepUpHeight = 1.15f,
            Engine::f32 maxDropHeight = 3.5f) noexcept;

        // Computes world-space sword blade base & tip positions for TrailPass.
        static bool ComputeWeaponTrailPoints(
            const Engine::Scene::EntityRecord& character,
            const CharacterArchetype* archetype,
            Engine::Rendering::MeshLibrary& meshLibrary,
            System::Math::Vector3& outBaseWS,
            System::Math::Vector3& outTipWS,
            const System::Math::Vector3* overrideBaseOffset = nullptr,
            const System::Math::Vector3* overrideTipOffset = nullptr);

        // Case-insensitive bone lookup on a skeleton (handles hand_r / Hand_R seamlessly).
        [[nodiscard]] static Engine::i32 FindBoneIndexCaseInsensitive(
            const Engine::Animation::Skeleton& skeleton,
            const std::string& boneName) noexcept;

        // Shared character utilities (eliminating duplicated helpers across Player/Enemy/Combat).
        [[nodiscard]] static bool IsExternalModelPath(const std::string& path) noexcept;
        [[nodiscard]] static Engine::f32 WrapAngleRad(Engine::f32 angle) noexcept;
        static void RotateTowardYaw(
            Engine::Scene::EntityRecord& entity,
            Engine::f32 targetYawRad,
            Engine::f32 turnSpeed,
            Engine::f32 deltaTimeSec) noexcept;
        static void MoveHorizontalWithCollision(
            const Engine::Scene::World& world,
            Engine::Scene::EntityRecord& entity,
            Engine::f32 dirX,
            Engine::f32 dirZ,
            Engine::f32 speed,
            Engine::f32 deltaTimeSec) noexcept;
        [[nodiscard]] static System::Math::Vector3 ComputeKnockbackDirection(
            const Engine::Scene::EntityRecord& attacker,
            const Engine::Scene::EntityRecord& target) noexcept;
        [[nodiscard]] static std::string ResolveClipName(
            const Engine::Rendering::GPUMesh* mesh,
            std::initializer_list<const char*> candidates);

        // Shared debug wireframe drawing for HitBox volumes & timeline preview events.
        static void DebugDrawHitBoxVolume(
            Engine::Rendering::DebugPass& DebugPass,
            const Engine::Animation::ActiveHitBoxVolume& hb,
            const System::Math::Vector4& color,
            int segments = 16);
        static void DebugDrawHitBoxEvent(
            Engine::Rendering::DebugPass& DebugPass,
            const Engine::Scene::EntityRecord& entity,
            const Engine::Animation::Skeleton& skeleton,
            const Engine::Animation::HitBoxNotifyData& hbData,
            const System::Math::Vector4& color,
            int segments = 16);

    protected:
        Engine::Scene::EntityId m_entityId{};
    };
} // namespace Game
