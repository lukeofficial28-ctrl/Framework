#pragma once

#include "Engine/Animation/AnimationNotifySystem.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/Passes/ParticlePass.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/GameConfigManager.h"
#include "Application/Scripts/Stage/BattleRecordSystem.h"

#include <string>
#include <unordered_set>
#include <vector>

namespace Game
{
    struct DamagePopup
    {
        System::Math::Vector3 WorldPosition{ 0.0f, 0.0f, 0.0f };
        Engine::i32 DamageAmount = 0;
        std::string CustomText;
        Engine::f32 Age = 0.0f;
        Engine::f32 Lifetime = 0.90f;
        bool IsPlayerDamaged = false;
        bool IsCritical = false;
        bool IsArmoredResisted = false;
    };

    struct DamageDirectionIndicator
    {
        System::Math::Vector3 SourceWorldPos{ 0.0f, 0.0f, 0.0f };
        Engine::f32 Age = 0.0f;
        Engine::f32 Lifetime = 0.72f;
        bool IsHeavy = false;
    };

    // Decoupled hook interface implemented by EnemyAISystem so CombatSystem never depends on Enemy AI internals.
    class ICombatEnemyHooks
    {
    public:
        virtual ~ICombatEnemyHooks() = default;
        [[nodiscard]] virtual bool IsEnemyInRecovery(Engine::u32 enemyGen) const noexcept = 0;
        [[nodiscard]] virtual bool IsEnemyInLockedRecovery(Engine::u32 enemyGen) const noexcept = 0;
        virtual void OnEnemyInterrupted(Engine::Scene::EntityRecord& enemy) = 0;
        virtual void OnEnemyShieldBroken(
            Engine::Scene::EntityRecord& enemy,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager) = 0;
        virtual void OnEnemyDefeated(
            Engine::Scene::EntityRecord& enemy,
            Engine::Rendering::SceneCamera& camera) = 0;
    };

    struct CombatJuiceSignals
    {
        bool ImpactLight = false;
        bool ImpactHeavy = false;
        bool PlayerHitLight = false;
        bool PlayerHitHeavy = false;
        bool KillFinishWave = false;
        bool KillFinishBoss = false;
        bool HasHitLight = false;
        System::Math::Vector3 HitLightPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 HitLightColor{ 0.30f, 0.85f, 1.00f };
        Engine::f32 HitLightRadius = 7.5f;
        Engine::f32 HitLightIntensity = 6.5f;
        bool HasKillBurst = false;
        System::Math::Vector3 KillBurstPos{ 0.0f, 0.0f, 0.0f };
        bool KillBurstIsBossOrWave = false;
    };

    // Pure data-driven combat resolution system:
    // HitBox/HurtBox resolution, Damage, Shield, Poise, Knockback, HitStop, HitFlash, Death, Combo & Popups.
    class CombatSystem final
    {
    public:
        CombatSystem() = default;

        void BindConfig(const Engine::Serialization::CombatConfig* config) noexcept { m_config = config; }
        void BindEnemyHooks(ICombatEnemyHooks* hooks) noexcept { m_enemyHooks = hooks; }

        [[nodiscard]] const Engine::Serialization::CombatConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::CombatConfig kDefault{};
            return m_config ? *m_config : kDefault;
        }

        void Reset(Engine::Scene::World& world);

        // Checks an attacker's active HitBoxes against opposing team hurtboxes/weakpoints.
        // Returns true if the player took damage this call.
        bool ProcessAttackerHitBoxes(
            Engine::Scene::EntityRecord& attacker,
            Engine::u32 attackSwingId,
            const std::vector<Engine::Animation::ActiveHitBoxVolume>& hitBoxes,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager,
            Engine::u32* outEnemyHitsLanded = nullptr,
            Engine::f32 extraDamageMultiplier = 1.0f,
            BattleRecordSystem* battleRecord = nullptr,
            Engine::f32 poiseDamageMultiplier = 1.0f);

        // Direct AoE/rail damage helper (used by Player ULT multi-hit & finisher).
        Engine::u32 ApplyDirectDamage(
            Engine::Scene::EntityRecord& attacker,
            Engine::Scene::EntityRecord& target,
            Engine::f32 rawDamage,
            Engine::f32 knockbackForce,
            Engine::f32 hitStopSec,
            bool isCritical,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager,
            BattleRecordSystem* battleRecord = nullptr);

        void PushCalloutPopup(
            const System::Math::Vector3& worldPos,
            const std::string& text,
            bool isCritical = true);

        void ReplaceCalloutPopup(
            const System::Math::Vector3& worldPos,
            const std::string& text,
            const std::string& matchSubstring,
            bool isCritical = false);

        void PushOmenGlintLight(const System::Math::Vector3& worldPos, bool isUnblockable) noexcept
        {
            m_juiceSignals.HasHitLight = true;
            m_juiceSignals.HitLightPos = worldPos;
            m_juiceSignals.HitLightColor = isUnblockable
                ? System::Math::Vector3{ 1.00f, 0.10f, 0.24f }
                : System::Math::Vector3{ 1.00f, 0.78f, 0.16f };
            m_juiceSignals.HitLightRadius = isUnblockable ? 10.5f : 8.0f;
            m_juiceSignals.HitLightIntensity = isUnblockable ? 10.0f : 7.5f;
        }

        // Updates HitStop, HitFlash, Invincibility, Knockback, Death clips, Combo timer, Kill-Slow, and Popups.
        void Update(
            Engine::f32 deltaTimeSec,
            Engine::f32 unscaledDeltaTimeSec,
            Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary);

        [[nodiscard]] Engine::f32 GetKillSlowTimeScale() const noexcept
        {
            return (m_killSlowTimer > 0.0f) ? GetConfig().KillSlowTimeScale : 1.0f;
        }
        [[nodiscard]] const std::vector<DamagePopup>& GetDamagePopups() const noexcept { return m_damagePopups; }
        [[nodiscard]] const std::vector<DamageDirectionIndicator>& GetDamageDirIndicators() const noexcept { return m_damageDirIndicators; }
        [[nodiscard]] Engine::u32 GetPlayerComboCount() const noexcept { return m_playerComboCount; }
        [[nodiscard]] Engine::u32 GetMaxComboAchieved() const noexcept { return m_maxComboAchieved; }
        [[nodiscard]] Engine::u32 GetTotalEnemyCount() const noexcept { return m_totalEnemyCount; }
        [[nodiscard]] Engine::u32 GetAliveEnemyCount() const noexcept { return m_aliveEnemyCount; }
        [[nodiscard]] Engine::u32 GetDefeatedEnemyCount() const noexcept { return m_defeatedEnemyCount; }
        [[nodiscard]] Engine::f32 GetBattleElapsedSeconds() const noexcept { return m_battleElapsedSeconds; }
        [[nodiscard]] Engine::f32 GetComboTimerRatio() const noexcept
        {
            const Engine::f32 maxSec = std::max(0.1f, GetConfig().ComboResetSec);
            return (m_comboResetTimer > 0.0f) ? (m_comboResetTimer / maxSec) : 0.0f;
        }
        [[nodiscard]] CombatJuiceSignals ConsumeJuiceSignals() noexcept
        {
            const CombatJuiceSignals out = m_juiceSignals;
            m_juiceSignals = {};
            return out;
        }

    private:
        struct DamagePacket
        {
            Engine::f32 RawDamage = 0.0f;
            Engine::f32 DamageMultiplier = 1.0f;
            Engine::f32 ExtraDamageMultiplier = 1.0f;
            Engine::f32 PoiseDamageMultiplier = 1.0f;
            Engine::f32 KnockbackForce = 0.0f;
            Engine::f32 HitStopSec = 0.0f;
            System::Math::Vector3 ContactPoint{ 0.0f, 0.0f, 0.0f };
            std::string CustomHitVfxPath;
            bool IsCritical = false;
            bool IsUnblockable = false;
            bool IsDirectAoE = false;
            bool CanTriggerCounter = false;
            bool CanTriggerHitReact = true;
        };

        bool ApplyDamageInternal(
            Engine::Scene::EntityRecord& attacker,
            Engine::Scene::EntityRecord& target,
            const DamagePacket& packet,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager,
            BattleRecordSystem* battleRecord);

        void ApplyShieldDamage(
            Engine::Scene::EntityRecord& attacker,
            Engine::Scene::EntityRecord& target,
            Engine::f32 rawDamage,
            const System::Math::Vector3& contactPoint,
            bool isCritical,
            Engine::Rendering::SceneCamera& camera,
            Engine::Rendering::ParticlePass& ParticlePass,
            Engine::Audio::AudioManager& audioManager,
            BattleRecordSystem* battleRecord);

        void HandleTargetDefeated(
            Engine::Scene::EntityRecord& target,
            bool isDirectKill,
            Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& camera,
            Engine::Audio::AudioManager& audioManager,
            BattleRecordSystem* battleRecord);

        void RecordPlayerComboHit(BattleRecordSystem* battleRecord);
        void TriggerHitReactAnimation(Engine::Scene::EntityRecord& target);

        static Engine::u64 MakeHitRecordKey(
            Engine::u32 attackerGen,
            Engine::u32 swingId,
            Engine::u32 hitBoxIndex,
            Engine::u32 targetGen) noexcept;

        std::unordered_set<Engine::u64> m_hitRecords;
        std::vector<DamagePopup> m_damagePopups;
        std::vector<DamageDirectionIndicator> m_damageDirIndicators;
        Engine::u32 m_playerComboCount = 0;
        Engine::u32 m_maxComboAchieved = 0;
        Engine::f32 m_comboResetTimer = 0.0f;
        Engine::u32 m_totalEnemyCount = 0;
        Engine::u32 m_aliveEnemyCount = 0;
        Engine::u32 m_defeatedEnemyCount = 0;
        Engine::f32 m_battleElapsedSeconds = 0.0f;
        Engine::f32 m_killSlowTimer = 0.0f;
        CombatJuiceSignals m_juiceSignals{};
        const Engine::Serialization::CombatConfig* m_config = nullptr;
        ICombatEnemyHooks* m_enemyHooks = nullptr;
    };
} // namespace Game
