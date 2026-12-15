#pragma once

#include "System/Core/CoreTypes.h"

#include <string>

namespace Engine::Scene
{
    struct EnemyAIComponent
    {
        // Activation & Navigation
        bool Enabled = false;
        bool CanAttack = true;  // False for passive training dummy
        bool UseNavMesh = true; // Use Recast/Detour NavMesh pathfinding when baked
        std::string ActionSetId; // Matches Assets/Data/Actions/<ActionSetId>.actions.json

        // Core AI Ranges & Timings
        f32 AggroRange = 12.0f;
        f32 AttackRange = 2.25f;
        f32 MoveSpeed = 2.8f;
        f32 AttackCooldown = 2.4f;
        f32 CooldownTimer = 1.0f;

        // Live Combat / Action State Mirror (read by HUD, Inspector, TestLab)
        bool IsAttacking = false;
        bool IsHitReacting = false;
        bool HasSuperArmor = false;
        bool ForceAttackNow = false;          // TestLab trigger: immediately start Windup -> Active
        u8 CurrentAttackPhase = 0;            // 0: None, 1: Windup (Omen), 2: Active, 3: Recovery (Rear_Gap)
        f32 CurrentPhaseRatio = 0.0f;         // 0..1 progress of current phase
        bool CurrentAttackUnblockable = false;
        f32 TelegraphBlinkPhase = 0.0f;
        u32 AttackSwingId = 0;

        // Data-driven Clip Names (populated from Assets/Data/Characters/<CharId>.character.json)
        std::string IdleClipName = "Idle";
        std::string MoveClipName = "Run";
        std::string HitClipName = "Hit";
        std::string DiedClipName = "Died";
        std::string RoarClipName = "Roar";

        // Boss Roar Timings & Runtime State
        f32 InitialRoarDuration = 0.0f;
        f32 EnrageRoarDuration = 0.0f;
        bool HasInitialRoared = true;
        bool IsInitialRoaring = false;
        bool PendingEnrageRoar = false;
        bool IsEnrageRoaring = false;
        f32 RoarTimer = 0.0f;

        // Hovering & Particle-Formation Capabilities (data-driven via *.character.json)
        bool HoverStationary = false;
        f32 HoverHeight = 4.2f;
        f32 HoverBobAmplitude = 0.15f;
        f32 HoverBobSpeed = 1.5f;

        bool ParticleFormationEnabled = false;
        u32 FormationParticleCount = 1024u;
        f32 FormationShellRadius = 1.85f;
        f32 FormationRing1Radius = 4.50f;
        f32 FormationRing2Radius = 7.20f;
        f32 FormationRing3Radius = 10.50f;
        f32 FormationRibbonMaxRadius = 12.50f;
        f32 FormationRibbonHeight = 5.50f;
        f32 FormationSatelliteRadius = 14.50f;
        f32 FormationSatelliteHeight = 4.20f;
        f32 FormationAttackAmbientRatio = 0.30f;
        f32 FormationCoreScale = 1.10f;

        void ResetRuntimeState(f32 initialCooldownSec = 1.0f) noexcept
        {
            IsAttacking = false;
            IsHitReacting = false;
            HasSuperArmor = false;
            ForceAttackNow = false;
            CurrentAttackPhase = 0;
            CurrentPhaseRatio = 0.0f;
            CurrentAttackUnblockable = false;
            TelegraphBlinkPhase = 0.0f;
            CooldownTimer = initialCooldownSec;
            AttackSwingId = 0;
            HasInitialRoared = (InitialRoarDuration <= 0.01f);
            IsInitialRoaring = false;
            PendingEnrageRoar = false;
            IsEnrageRoaring = false;
            RoarTimer = 0.0f;
        }
    };
} // namespace Engine::Scene
