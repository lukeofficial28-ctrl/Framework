#pragma once

#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"

#include <string>

namespace Engine::Scene
{
    enum class CombatTeam : u8
    {
        Neutral = 0,
        Player,
        Enemy
    };

    struct CombatComponent
    {
        // Identity & Core Stats
        bool Enabled = false;
        CombatTeam Team = CombatTeam::Neutral;
        std::string DisplayLabel;
        f32 MaxHP = 100.0f;
        f32 CurrentHP = 100.0f;
        f32 MinHP = 0.0f; // Non-zero during tutorial steps to prevent premature kill
        f32 MaxStamina = 100.0f;
        f32 CurrentStamina = 100.0f;
        f32 BaseAttackPower = 25.0f;
        f32 IncomingDamageMultiplier = 1.0f; // Modified by Player stance (Heavy 0.85x vs Speed 1.35x)
        f32 HurtBoxRadius = 0.45f;
        f32 HurtBoxHeight = 1.80f;

        // Data-driven reaction/death clip names (populated from *.character.json)
        std::string HitClipName = "Hit";
        std::string DiedClipName = "Died";

        // Poise / Stagger Gauge & Boss Enrage
        f32 MaxPoise = 0.0f; // 0 = normal flinch; > 0 = poise gauge boss/armored unit
        f32 CurrentPoise = 0.0f;
        f32 PoiseRecoverDelay = 0.0f;
        f32 PoiseBreakTimer = 0.0f;
        bool IsPoiseBroken = false;
        bool IsEnraged = false;
        bool IsBoss = false;
        std::string PartnerEntityName; // Twin-boss partner death triggers instant Enrage

        // Destructible Outer Shield & Exposed-Core Fall-Down Mechanic (data-driven via *.character.json)
        f32 MaxShieldHP = 0.0f; // 0 = no outer shield; > 0 = protects main HP until broken
        f32 CurrentShieldHP = 0.0f;
        f32 EnragedShieldMult = 1.15f;
        bool IsShieldBroken = false;
        f32 ShieldBrokenTimer = 0.0f;
        f32 ShieldBrokenDuration = 6.5f;
        f32 ShieldBrokenDamageCap = 480.0f;
        f32 ShieldBrokenStartHP = 0.0f;
        bool ExposeWeakPointOnRecovery = false;
        bool WeakPointActive = false;
        System::Math::Vector3 WeakPointPosition{ 0.0f, 0.0f, 0.0f };
        f32 WeakPointRadius = 2.6f;
        bool CubeDisintegrationOnDeath = false;

        // Runtime transient combat state
        f32 HitFlashTimer = 0.0f;
        f32 HitStopTimer = 0.0f;
        f32 InvincibleTimer = 0.0f;
        f32 RespawnTimer = 0.0f;
        System::Math::Vector3 KnockbackVelocity{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 SpawnPosition{ 0.0f, 0.0f, 0.0f };
        bool HasRecordedSpawnPos = false;
        bool IsDead = false;

        [[nodiscard]] bool IsAlive() const noexcept { return Enabled && !IsDead; }
        [[nodiscard]] bool HasActiveOuterShield() const noexcept { return MaxShieldHP > 0.0f && !IsShieldBroken; }
        [[nodiscard]] bool HasActivePoiseArmor() const noexcept { return MaxPoise > 0.0f && !IsPoiseBroken; }
        [[nodiscard]] f32 GetActiveMaxShieldHP() const noexcept { return MaxShieldHP * (IsEnraged ? EnragedShieldMult : 1.0f); }

        void ResetRuntimeState() noexcept
        {
            CurrentHP = MaxHP;
            MinHP = 0.0f;
            CurrentStamina = MaxStamina;
            CurrentPoise = MaxPoise;
            PoiseRecoverDelay = 0.0f;
            PoiseBreakTimer = 0.0f;
            IsPoiseBroken = false;
            IsEnraged = false;
            CurrentShieldHP = MaxShieldHP;
            IsShieldBroken = false;
            ShieldBrokenTimer = 0.0f;
            ShieldBrokenStartHP = MaxHP;
            WeakPointActive = false;
            HitFlashTimer = 0.0f;
            HitStopTimer = 0.0f;
            InvincibleTimer = 0.0f;
            RespawnTimer = 0.0f;
            KnockbackVelocity = { 0.0f, 0.0f, 0.0f };
            IsDead = false;
        }
    };
} // namespace Engine::Scene
