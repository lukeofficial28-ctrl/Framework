#include "Application/Scripts/Character/CombatSystem.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Engine/Physics/CollisionSystem.h"
#include "Application/Scripts/Character/CombatHitGeometry.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Game
{
    void CombatSystem::Reset(Engine::Scene::World& world)
    {
        m_hitRecords.clear();
        m_damagePopups.clear();
        m_damageDirIndicators.clear();
        m_playerComboCount = 0;
        m_maxComboAchieved = 0;
        m_comboResetTimer = 0.0f;
        m_totalEnemyCount = 0;
        m_aliveEnemyCount = 0;
        m_defeatedEnemyCount = 0;
        m_battleElapsedSeconds = 0.0f;
        m_killSlowTimer = 0.0f;

        for (auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.Combat.Enabled)
            {
                continue;
            }
            if (entity.Combat.Team == Engine::Scene::CombatTeam::Enemy)
            {
                ++m_totalEnemyCount;
                ++m_aliveEnemyCount;
            }

            entity.Combat.ResetRuntimeState();
            if (!entity.Combat.HasRecordedSpawnPos)
            {
                entity.Combat.SpawnPosition = entity.Transform.Position;
                entity.Combat.HasRecordedSpawnPos = true;
            }
            entity.Transform.RotationEuler.X = 0.0f;
            entity.Transform.Dirty = true;
            entity.Animator.TimeScale = 1.0f;
            entity.MeshRenderer.EmissiveColor = { 0.0f, 0.0f, 0.0f };
        }
    }

    Engine::u64 CombatSystem::MakeHitRecordKey(
        Engine::u32 attackerGen,
        Engine::u32 swingId,
        Engine::u32 hitBoxIndex,
        Engine::u32 targetGen) noexcept
    {
        const Engine::u32 subSwing = ((swingId & 0xFFFFFu) << 4) | (hitBoxIndex & 0xFu);
        return (static_cast<Engine::u64>(attackerGen & 0xFFFFu) << 48) |
               (static_cast<Engine::u64>(subSwing & 0xFFFFFFu) << 24) |
               static_cast<Engine::u64>(targetGen & 0xFFFFFFu);
    }

    void CombatSystem::PushCalloutPopup(
        const System::Math::Vector3& worldPos,
        const std::string& text,
        bool isCritical)
    {
        DamagePopup pop{};
        pop.WorldPosition = worldPos;
        pop.CustomText = text;
        pop.IsCritical = isCritical;
        pop.Lifetime = GetConfig().CalloutLifetimeSec;
        m_damagePopups.push_back(std::move(pop));
    }

    void CombatSystem::ReplaceCalloutPopup(
        const System::Math::Vector3& worldPos,
        const std::string& text,
        const std::string& matchSubstring,
        bool isCritical)
    {
        if (!matchSubstring.empty())
        {
            std::erase_if(m_damagePopups, [&](const DamagePopup& p)
            {
                return p.CustomText.find(matchSubstring) != std::string::npos;
            });
        }
        PushCalloutPopup(worldPos, text, isCritical);
    }

    void CombatSystem::RecordPlayerComboHit(BattleRecordSystem* battleRecord)
    {
        const auto& cfg = GetConfig();
        ++m_playerComboCount;
        m_maxComboAchieved = std::max(m_maxComboAchieved, m_playerComboCount);
        m_comboResetTimer = cfg.ComboResetSec;
        if (battleRecord)
        {
            battleRecord->RecordComboHit(static_cast<Engine::i32>(m_playerComboCount));
        }
    }

    void CombatSystem::TriggerHitReactAnimation(Engine::Scene::EntityRecord& target)
    {
        if (m_enemyHooks)
        {
            m_enemyHooks->OnEnemyInterrupted(target);
        }
        target.EnemyAI.IsAttacking = false;
        target.EnemyAI.HasSuperArmor = false;
        target.EnemyAI.IsHitReacting = true;

        std::string hitClip = !target.Combat.HitClipName.empty()
            ? target.Combat.HitClipName
            : (!target.EnemyAI.HitClipName.empty()
                ? target.EnemyAI.HitClipName
                : (CharacterBase::IsExternalModelPath(target.MeshRenderer.MeshAssetPath) ? "Hit" : "Hit_React"));
        target.Animator.CrossFadeTo(hitClip, 0.05f, false, 0.0f);
    }

    void CombatSystem::HandleTargetDefeated(
        Engine::Scene::EntityRecord& target,
        bool isDirectKill,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Audio::AudioManager& audioManager,
        BattleRecordSystem* battleRecord)
    {
        const auto& cfg = GetConfig();
        target.Combat.IsDead = true;
        target.Combat.RespawnTimer = 0.0f;
        target.EnemyAI.IsAttacking = false;
        target.EnemyAI.HasSuperArmor = false;

        if (m_enemyHooks)
        {
            m_enemyHooks->OnEnemyDefeated(target, camera);
        }

        if (target.Combat.Team == Engine::Scene::CombatTeam::Enemy)
        {
            ++m_defeatedEnemyCount;
            m_aliveEnemyCount = (m_aliveEnemyCount > 0) ? (m_aliveEnemyCount - 1) : 0;
            audioManager.PlayCue3D(cfg.AudioCues.EnemyDefeat, target.Transform.Position);
            if (battleRecord)
            {
                battleRecord->RecordEnemyDefeated();
            }

            Engine::u32 remAlive = 0;
            for (const auto& e : world.GetEntities())
            {
                if (e.Active && e.Combat.IsAlive() && e.Combat.Team == Engine::Scene::CombatTeam::Enemy)
                {
                    ++remAlive;
                }
            }
            const bool isBigFinish = target.Combat.IsBoss || (remAlive == 0);
            m_juiceSignals.HasKillBurst = true;
            m_juiceSignals.KillBurstPos = target.Transform.Position;
            m_juiceSignals.KillBurstIsBossOrWave = isBigFinish;

            if (isDirectKill)
            {
                if (target.Combat.IsBoss)
                {
                    m_killSlowTimer = cfg.KillSlowBossSec;
                    m_juiceSignals.KillFinishBoss = true;
                    camera.AddShake(cfg.ShakeBossDirectKill.Amplitude, cfg.ShakeBossDirectKill.Duration);
                    camera.AddRollKick(2.6f, 0.30f);
                }
            }
            else if (isBigFinish)
            {
                m_killSlowTimer = target.Combat.IsBoss ? cfg.KillSlowBossSec : cfg.KillSlowWaveSec;
                if (target.Combat.IsBoss) m_juiceSignals.KillFinishBoss = true;
                else m_juiceSignals.KillFinishWave = true;
                camera.AddShake(cfg.ShakeKill.Amplitude, cfg.ShakeKill.Duration);
                camera.AddRollKick(target.Combat.IsBoss ? 2.6f : 1.7f, 0.28f);
            }
        }
        ENGINE_LOG_INFO("Combat", target.Name + " defeated!");
    }

    void CombatSystem::ApplyShieldDamage(
        Engine::Scene::EntityRecord& attacker,
        Engine::Scene::EntityRecord& target,
        Engine::f32 rawDamage,
        const System::Math::Vector3& contactPoint,
        bool isCritical,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Audio::AudioManager& audioManager,
        BattleRecordSystem* battleRecord)
    {
        if (target.Combat.IsDead || target.Combat.IsShieldBroken || target.Combat.CurrentShieldHP <= 0.0f)
        {
            return;
        }
        const auto& cfg = GetConfig();
        const Engine::i32 finalDmg = std::max<Engine::i32>(1, static_cast<Engine::i32>(std::round(rawDamage)));
        target.Combat.CurrentShieldHP = std::max(0.0f, target.Combat.CurrentShieldHP - static_cast<Engine::f32>(finalDmg));
        target.Combat.HitFlashTimer = cfg.ShieldHitFlashDurationSec;
        if (target.Combat.MaxPoise > 0.0f && target.Combat.MaxShieldHP > 0.0f)
        {
            target.Combat.CurrentPoise = target.Combat.MaxPoise *
                std::clamp(target.Combat.CurrentShieldHP / target.Combat.MaxShieldHP, 0.0f, 1.0f);
        }

        if (attacker.Combat.Team == Engine::Scene::CombatTeam::Player)
        {
            RecordPlayerComboHit(battleRecord);
        }

        ParticlePass.SpawnEffect(
            isCritical ? cfg.VfxPlayerSwordHeavy : cfg.VfxPlayerSwordSlash,
            contactPoint,
            { 0.0f, 1.0f, 0.0f },
            isCritical ? 1.15f : 0.95f);
        audioManager.PlayCue(isCritical ? cfg.AudioCues.HitHeavy : cfg.AudioCues.HitLight);
        camera.AddShake(cfg.ShakeEnemyHit.Amplitude, cfg.ShakeEnemyHit.Duration);

        DamagePopup pop{};
        pop.WorldPosition = { contactPoint.X, contactPoint.Y + 0.45f, contactPoint.Z };
        pop.DamageAmount = finalDmg;
        pop.Lifetime = cfg.PopupLifetimeSec;
        pop.IsPlayerDamaged = false;
        pop.IsCritical = isCritical;
        m_damagePopups.push_back(pop);

        if (target.Combat.CurrentShieldHP <= 0.0f)
        {
            target.Combat.IsShieldBroken = true;
            target.Combat.ShieldBrokenTimer = 0.0f;
            target.Combat.ShieldBrokenStartHP = target.Combat.CurrentHP;
            target.Combat.WeakPointActive = false;
            target.Combat.IsPoiseBroken = true;
            target.Combat.PoiseBreakTimer = target.Combat.ShieldBrokenDuration;
            target.Combat.InvincibleTimer = 0.0f;
            target.EnemyAI.IsAttacking = false;
            target.EnemyAI.HasSuperArmor = false;

            const System::Math::Vector3 corePos = target.Transform.Position;
            PushCalloutPopup({ corePos.X, corePos.Y + 1.25f, corePos.Z }, cfg.Callouts.ShieldBreak, true);
            PushCalloutPopup({ corePos.X, corePos.Y + 0.55f, corePos.Z }, cfg.Callouts.CoreExposed, true);
            ParticlePass.SpawnEffect(cfg.VfxPlayerCounterBreak, corePos, { 0.0f, 1.0f, 0.0f }, 1.55f);
            camera.AddShake(cfg.Formation.ShakeShieldBreak.Amplitude, cfg.Formation.ShakeShieldBreak.Duration);
            m_juiceSignals.ImpactHeavy = true;
            m_juiceSignals.HasHitLight = true;
            m_juiceSignals.HitLightPos = corePos;
            m_juiceSignals.HitLightColor = { 0.18f, 0.90f, 1.00f };
            m_juiceSignals.HitLightRadius = 12.0f;
            m_juiceSignals.HitLightIntensity = 12.0f;
            audioManager.PlayCue(cfg.AudioCues.ShieldBreak);
            if (battleRecord)
            {
                battleRecord->RecordPoiseBreak();
            }
            if (m_enemyHooks)
            {
                m_enemyHooks->OnEnemyShieldBroken(target, camera, ParticlePass, audioManager);
            }
        }
    }

    bool CombatSystem::ApplyDamageInternal(
        Engine::Scene::EntityRecord& attacker,
        Engine::Scene::EntityRecord& target,
        const DamagePacket& packet,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Audio::AudioManager& audioManager,
        BattleRecordSystem* battleRecord)
    {
        const auto& cfg = GetConfig();
        const bool attackerIsPlayer = (attacker.Combat.Team == Engine::Scene::CombatTeam::Player);
        const bool targetIsPlayer = (target.Combat.Team == Engine::Scene::CombatTeam::Player);

        // Counter Hit (hitting an enemy during vulnerable Recovery phase) & Poise Break bonus
        const bool isCounterHit = packet.CanTriggerCounter &&
                                  attackerIsPlayer &&
                                  target.EnemyAI.Enabled &&
                                  m_enemyHooks &&
                                  m_enemyHooks->IsEnemyInRecovery(target.Id.Generation);
        const Engine::f32 counterMult = isCounterHit ? cfg.CounterMultiplier : 1.0f;
        const Engine::f32 breakMult = target.Combat.IsPoiseBroken ? cfg.PoiseBreakMultiplier : 1.0f;

        const bool isBossRoaring = target.Combat.IsBoss && (target.EnemyAI.IsInitialRoaring || target.EnemyAI.IsEnrageRoaring);
        const Engine::f32 roarArmorMult = isBossRoaring
            ? 0.10f
            : ((target.Combat.IsBoss && target.EnemyAI.HasSuperArmor && !target.EnemyAI.IsAttacking) ? 0.35f : 1.0f);

        // Armored Crab conditional heavy carapace: reduces normal hits by 55% while Poise is intact;
        // bypassed by Recovery Counter, Flash Counter / Switch Heavy, Plunge / ULT, or broken via Poise Break!
        const bool isArmoredCrab = attackerIsPlayer && (target.EnemyAI.ActionSetId == "Crab") && target.Combat.HasActivePoiseArmor();
        const bool armorPierced = isCounterHit || packet.IsCritical || packet.IsDirectAoE ||
                                  (packet.ExtraDamageMultiplier >= 1.25f);
        const bool resistedByCarapace = isArmoredCrab && !armorPierced;
        const Engine::f32 carapaceMult = resistedByCarapace ? 0.45f : 1.0f;

        const Engine::f32 incomingMult = std::clamp(target.Combat.IncomingDamageMultiplier, 0.25f, 3.0f);
        const Engine::f32 scaledDamage = packet.RawDamage * counterMult * breakMult * roarArmorMult * carapaceMult * incomingMult;
        const Engine::i32 finalDamage = (scaledDamage <= 0.0f)
            ? 0
            : std::max<Engine::i32>(1, static_cast<Engine::i32>(std::round(scaledDamage)));
        if (finalDamage > 0)
        {
            target.Combat.CurrentHP = std::max(
                target.Combat.MinHP,
                target.Combat.CurrentHP - static_cast<Engine::f32>(finalDamage));
        }

        bool triggeredPoiseBreak = false;
        if (attackerIsPlayer)
        {
            RecordPlayerComboHit(battleRecord);
            if (isCounterHit)
            {
                if (battleRecord) battleRecord->RecordCounterHit();
                PushCalloutPopup(
                    { packet.ContactPoint.X, packet.ContactPoint.Y + 0.85f, packet.ContactPoint.Z },
                    cfg.Callouts.Counter,
                    true);
            }

            if (target.Combat.HasActivePoiseArmor() && !isBossRoaring)
            {
                const Engine::f32 poiseDmg = packet.IsDirectAoE
                    ? (packet.IsCritical ? cfg.PoiseDirectCriticalDamage : cfg.PoiseDirectNormalDamage)
                    : (cfg.PoiseBaseDamage * packet.DamageMultiplier *
                       std::max(0.1f, packet.PoiseDamageMultiplier) *
                       (isCounterHit ? cfg.PoiseCounterMultiplier : 1.0f) *
                       (packet.ExtraDamageMultiplier > cfg.HeavyExtraMultiplierThreshold ? cfg.PoiseHeavyMultiplier : 1.0f));

                target.Combat.CurrentPoise = std::max(0.0f, target.Combat.CurrentPoise - poiseDmg);
                const bool isCrabTarget = (target.EnemyAI.ActionSetId == "Crab");
                target.Combat.PoiseRecoverDelay = isCrabTarget ? 1.05f : cfg.PoiseRecoverDelaySec;
                if (target.Combat.CurrentPoise <= 0.0f)
                {
                    triggeredPoiseBreak = true;
                    target.Combat.IsPoiseBroken = true;
                    target.Combat.PoiseBreakTimer = isCrabTarget
                        ? 3.1f
                        : cfg.PoiseBreakDurationSec;
                    if (!packet.IsDirectAoE)
                    {
                        TriggerHitReactAnimation(target);
                        camera.AddShake(cfg.ShakePoiseBreak.Amplitude, cfg.ShakePoiseBreak.Duration);
                    }
                    else
                    {
                        if (m_enemyHooks) m_enemyHooks->OnEnemyInterrupted(target);
                        target.EnemyAI.IsAttacking = false;
                        target.EnemyAI.HasSuperArmor = false;
                    }
                    const System::Math::Vector3 popPos = packet.IsDirectAoE
                        ? System::Math::Vector3{ target.Transform.Position.X, target.Transform.Position.Y + 2.1f, target.Transform.Position.Z }
                        : System::Math::Vector3{ packet.ContactPoint.X, packet.ContactPoint.Y + 1.15f, packet.ContactPoint.Z };
                    PushCalloutPopup(popPos, (target.EnemyAI.ActionSetId == "Crab") ? "ARMOR CRACKED!" : cfg.Callouts.PoiseBreak, true);
                    audioManager.PlayCue(cfg.AudioCues.PoiseBreak);
                    if (battleRecord) battleRecord->RecordPoiseBreak();
                    // Risk-reward micro-heal on Poise Break (+16 HP)
                    if (attacker.Combat.CurrentHP < attacker.Combat.MaxHP)
                    {
                        attacker.Combat.CurrentHP = std::min(attacker.Combat.MaxHP, attacker.Combat.CurrentHP + 16.0f);
                        audioManager.PlayCue("Heal", 0.60f, 1.0f);
                    }
                }
            }
        }
        else if (targetIsPlayer && finalDamage > 0)
        {
            // Post-hit anti-stunlock i-frames (0.55s) so multi-enemy waves can never chain-stunlock the player
            target.Combat.InvincibleTimer = std::max(target.Combat.InvincibleTimer, 0.55f);
            if (battleRecord) battleRecord->RecordHitTaken();
        }

        // Knockback velocity
        const auto kbDir = CharacterBase::ComputeKnockbackDirection(attacker, target);
        if (packet.IsDirectAoE)
        {
            if (packet.KnockbackForce > 0.01f)
            {
                target.Combat.KnockbackVelocity = { kbDir.X * packet.KnockbackForce, 0.0f, kbDir.Z * packet.KnockbackForce };
            }
        }
        else
        {
            const Engine::f32 defaultKb = (packet.DamageMultiplier >= cfg.HeavyHitMultiplierThreshold)
                ? cfg.Physics.DefaultHeavyKnockback
                : cfg.Physics.DefaultLightKnockback;
            const Engine::f32 knockStrength = (packet.KnockbackForce > 0.01f) ? packet.KnockbackForce : defaultKb;
            target.Combat.KnockbackVelocity = { kbDir.X * knockStrength, 0.0f, kbDir.Z * knockStrength };
        }

        // HitFlash & HitStop
        target.Combat.HitFlashTimer = cfg.HitFlashDurationSec;
        target.MeshRenderer.EmissiveColor = cfg.HitFlashEmissive;

        const Engine::f32 hitStop = packet.IsDirectAoE
            ? packet.HitStopSec
            : std::max(packet.HitStopSec, cfg.MinHitStopSec);
        if (hitStop > 0.0f)
        {
            // For multi-hit Direct AoE (ULT flash-dash), keep attacker motion smooth unless it's a critical finisher
            if (!packet.IsDirectAoE || packet.IsCritical)
            {
                attacker.Combat.HitStopTimer = std::max(attacker.Combat.HitStopTimer, hitStop);
            }
            target.Combat.HitStopTimer = std::max(target.Combat.HitStopTimer, hitStop);
        }

        // Camera Shake + Hit VFX + Audio Cue
        if (packet.IsDirectAoE)
        {
            const auto& shake = packet.IsCritical ? cfg.ShakeDirectCrit : cfg.ShakeDirectNormal;
            camera.AddShake(shake.Amplitude, shake.Duration);
            ParticlePass.SpawnEffect(
                cfg.VfxPlayerUltLightning,
                packet.ContactPoint,
                { kbDir.X, 0.4f, kbDir.Z },
                packet.IsCritical ? 1.28f : 0.88f);
            audioManager.PlayCue(packet.IsCritical ? cfg.AudioCues.HitHeavy : cfg.AudioCues.HitLight);
        }
        else
        {
            const bool isHeavyPlayerHit = (packet.DamageMultiplier >= cfg.HeavyHitMultiplierThreshold) ||
                                          (packet.ExtraDamageMultiplier >= cfg.HeavyExtraMultiplierThreshold);
            const bool isHeavyEnemyHit = packet.IsUnblockable ||
                                         (packet.DamageMultiplier >= cfg.HeavyEnemyMultiplierThreshold) ||
                                         cfg.IsHeavyEnemyActionSet(attacker.EnemyAI.ActionSetId);

            if (targetIsPlayer)
            {
                const auto& shake = cfg.ShakePlayerHit;
                const Engine::f32 scale = isHeavyEnemyHit ? 1.28f : 1.0f;
                camera.AddShake(shake.Amplitude * scale, shake.Duration * (isHeavyEnemyHit ? 1.15f : 1.0f));
                if (finalDamage > 0)
                {
                    if (isHeavyEnemyHit) m_juiceSignals.PlayerHitHeavy = true;
                    else m_juiceSignals.PlayerHitLight = true;
                    m_juiceSignals.HasHitLight = true;
                    m_juiceSignals.HitLightPos = packet.ContactPoint;
                    m_juiceSignals.HitLightColor = { 1.00f, 0.18f, 0.22f };
                    m_juiceSignals.HitLightRadius = 7.0f;
                    m_juiceSignals.HitLightIntensity = 7.5f;
                    m_damageDirIndicators.push_back(DamageDirectionIndicator{
                        attacker.Transform.Position,
                        0.0f,
                        isHeavyEnemyHit ? 0.85f : 0.68f,
                        isHeavyEnemyHit
                    });
                }
            }
            else if (triggeredPoiseBreak || isCounterHit)
            {
                camera.AddShake(cfg.ShakePoiseBreak.Amplitude, cfg.ShakePoiseBreak.Duration);
                m_juiceSignals.ImpactHeavy = true;
                m_juiceSignals.HasHitLight = true;
                m_juiceSignals.HitLightPos = packet.ContactPoint;
                m_juiceSignals.HitLightColor = triggeredPoiseBreak ? System::Math::Vector3{ 1.00f, 0.78f, 0.22f } : System::Math::Vector3{ 0.18f, 0.92f, 1.00f };
                m_juiceSignals.HitLightRadius = 9.5f;
                m_juiceSignals.HitLightIntensity = 9.5f;
            }
            else if (resistedByCarapace || isBossRoaring)
            {
                audioManager.PlayCue("WeaponSwap", 0.56f, 1.28f);
                audioManager.PlayCue(cfg.AudioCues.HitLight, 0.55f, 0.80f);
            }
            else if (isHeavyPlayerHit)
            {
                camera.AddShake(cfg.ShakeEnemyHit.Amplitude * 1.40f, cfg.ShakeEnemyHit.Duration * 1.25f);
                m_juiceSignals.ImpactLight = true;
                m_juiceSignals.HasHitLight = true;
                m_juiceSignals.HitLightPos = packet.ContactPoint;
                m_juiceSignals.HitLightColor = { 1.00f, 0.48f, 0.22f };
                m_juiceSignals.HitLightRadius = 8.0f;
                m_juiceSignals.HitLightIntensity = 7.5f;
            }
            else
            {
                camera.AddShake(cfg.ShakeEnemyHit.Amplitude * 0.72f, cfg.ShakeEnemyHit.Duration * 0.78f);
                m_juiceSignals.HasHitLight = true;
                m_juiceSignals.HitLightPos = packet.ContactPoint;
                m_juiceSignals.HitLightColor = { 0.35f, 0.85f, 1.00f };
                m_juiceSignals.HitLightRadius = 6.2f;
                m_juiceSignals.HitLightIntensity = 4.8f;
            }

            if (!packet.CustomHitVfxPath.empty())
            {
                ParticlePass.SpawnEffect(packet.CustomHitVfxPath, packet.ContactPoint, { kbDir.X, 0.35f, kbDir.Z }, 1.0f);
            }
            else if (attackerIsPlayer)
            {
                if (triggeredPoiseBreak || isCounterHit)
                {
                    ParticlePass.SpawnEffect(
                        cfg.VfxPlayerCounterBreak,
                        packet.ContactPoint,
                        { kbDir.X, 0.35f, kbDir.Z },
                        triggeredPoiseBreak ? 1.25f : 1.10f);
                }
                else if (resistedByCarapace || isBossRoaring)
            {
                audioManager.PlayCue("WeaponSwap", 0.56f, 1.28f);
                audioManager.PlayCue(cfg.AudioCues.HitLight, 0.55f, 0.80f);
            }
            else if (isHeavyPlayerHit)
                {
                    ParticlePass.SpawnEffect(cfg.VfxPlayerSwordHeavy, packet.ContactPoint, { kbDir.X, 0.35f, kbDir.Z }, 1.10f);
                }
                else
                {
                    const Engine::f32 slashScale = 0.92f + std::clamp(packet.DamageMultiplier * 0.14f, 0.0f, 0.24f);
                    ParticlePass.SpawnEffect(cfg.VfxPlayerSwordSlash, packet.ContactPoint, { kbDir.X, 0.35f, kbDir.Z }, slashScale);
                }
            }
            else
            {
                ParticlePass.SpawnEffect(
                    isHeavyEnemyHit ? cfg.VfxEnemyHeavySlam : cfg.VfxEnemyClaw,
                    packet.ContactPoint,
                    { kbDir.X, 0.35f, kbDir.Z },
                    packet.IsUnblockable ? 1.18f : 1.0f);
            }

            if (targetIsPlayer)
            {
                audioManager.PlayCue(isHeavyEnemyHit ? cfg.AudioCues.PlayerHitHeavy : cfg.AudioCues.PlayerHit);
            }
            else if (isCounterHit)
            {
                audioManager.PlayCue(cfg.AudioCues.CounterHit);
            }
            else if (resistedByCarapace || isBossRoaring)
            {
                audioManager.PlayCue("WeaponSwap", 0.56f, 1.28f);
                audioManager.PlayCue(cfg.AudioCues.HitLight, 0.55f, 0.80f);
            }
            else if (isHeavyPlayerHit)
            {
                const Engine::f32 stancePitch = attacker.Combat.IncomingDamageMultiplier > 1.15f ? 1.04f : 0.92f;
                const Engine::f32 comboRise = 1.0f + static_cast<Engine::f32>(std::min<Engine::u32>(m_playerComboCount, 12u)) * 0.006f;
                audioManager.PlayCue(cfg.AudioCues.HitHeavy, 1.0f, stancePitch * comboRise);
            }
            else
            {
                const Engine::f32 stancePitch = attacker.Combat.IncomingDamageMultiplier > 1.15f ? 1.04f : 0.92f;
                const Engine::f32 comboRise = 1.0f + static_cast<Engine::f32>(std::min<Engine::u32>(m_playerComboCount, 12u)) * 0.0075f;
                audioManager.PlayCue(cfg.AudioCues.HitLight, 1.0f, stancePitch * comboRise);
            }
        }

        // Floating 3D Damage Popup (deterministic scatter avoids stacking on rapid multi-hits)
        const Engine::u32 jitterHash = static_cast<Engine::u32>(m_damagePopups.size() * 73u + finalDamage * 17u + target.Id.Index * 31u);
        const Engine::f32 jAngle = static_cast<Engine::f32>(jitterHash % 360u) * 0.01745329f;
        const Engine::f32 jRad = 0.14f + static_cast<Engine::f32>((jitterHash >> 4) % 100u) * 0.0024f;
        const Engine::f32 jY = 0.28f + static_cast<Engine::f32>((jitterHash >> 8) % 100u) * 0.0028f;
        DamagePopup popup{};
        popup.WorldPosition = {
            packet.ContactPoint.X + std::cos(jAngle) * jRad,
            packet.ContactPoint.Y + jY,
            packet.ContactPoint.Z + std::sin(jAngle) * jRad
        };
        popup.DamageAmount = finalDamage;
        popup.Lifetime = cfg.PopupLifetimeSec;
        popup.IsPlayerDamaged = targetIsPlayer;
        popup.IsCritical = packet.IsCritical || isCounterHit;
        popup.IsArmoredResisted = resistedByCarapace || isBossRoaring;
        m_damagePopups.push_back(popup);

        // Enemy flinch / HitReact (unless SuperArmor, active Poise, or non-cancelable Recovery)
        if (packet.CanTriggerHitReact && target.EnemyAI.Enabled && !triggeredPoiseBreak)
        {
            const bool inLockedRecovery = m_enemyHooks && m_enemyHooks->IsEnemyInLockedRecovery(target.Id.Generation);
            if (!target.EnemyAI.HasSuperArmor && !target.Combat.HasActivePoiseArmor() && !inLockedRecovery)
            {
                TriggerHitReactAnimation(target);
            }
        }

        if (!packet.IsDirectAoE)
        {
            char logBuf[256]{};
            std::snprintf(
                logBuf, sizeof(logBuf),
                "%s hit %s for %d DMG! (HP: %.0f / %.0f, HitStop: %.2fs)",
                attacker.Name.c_str(),
                target.Name.c_str(),
                finalDamage,
                target.Combat.CurrentHP,
                target.Combat.MaxHP,
                hitStop);
            ENGINE_LOG_INFO("Combat", logBuf);
        }

        if (target.Combat.CurrentHP <= 0.0f)
        {
            HandleTargetDefeated(target, packet.IsDirectAoE, world, camera, audioManager, battleRecord);
        }

        return targetIsPlayer;
    }

    bool CombatSystem::ProcessAttackerHitBoxes(
        Engine::Scene::EntityRecord& attacker,
        Engine::u32 attackSwingId,
        const std::vector<Engine::Animation::ActiveHitBoxVolume>& hitBoxes,
        Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& ParticlePass,
        Engine::Audio::AudioManager& audioManager,
        Engine::u32* outEnemyHitsLanded,
        Engine::f32 extraDamageMultiplier,
        BattleRecordSystem* battleRecord,
        Engine::f32 poiseDamageMultiplier)
    {
        if (outEnemyHitsLanded) *outEnemyHitsLanded = 0;
        if (!attacker.Combat.IsAlive() || hitBoxes.empty())
        {
            return false;
        }

        const auto& cfg = GetConfig();
        const Engine::f32 clampedExtra = std::max(0.1f, extraDamageMultiplier);
        bool playerWasStruck = false;

        for (std::size_t hbIdx = 0; hbIdx < hitBoxes.size(); ++hbIdx)
        {
            const auto& hb = hitBoxes[hbIdx];
            if (!hb.IsActive)
            {
                continue;
            }

            for (auto& target : world.GetEntities())
            {
                if (!target.Active || !target.Combat.IsAlive())
                {
                    continue;
                }
                if (target.Id == attacker.Id || target.Combat.Team == attacker.Combat.Team)
                {
                    continue;
                }

                const Engine::u32 stableHitBoxId = static_cast<Engine::u32>(
                    (hb.SourceEventIndex >= 0) ? hb.SourceEventIndex : static_cast<Engine::i32>(hbIdx));
                const Engine::u64 hitKey = MakeHitRecordKey(
                    attacker.Id.Generation,
                    attackSwingId,
                    stableHitBoxId,
                    target.Id.Generation);
                if (m_hitRecords.find(hitKey) != m_hitRecords.end())
                {
                    continue;
                }

                System::Math::Vector3 contactPoint{};
                if (target.Combat.HasActiveOuterShield())
                {
                    if (target.Combat.WeakPointActive &&
                        CombatHitGeometry::CheckHitBoxVsSphere(hb, target.Combat.WeakPointPosition, target.Combat.WeakPointRadius, contactPoint))
                    {
                        m_hitRecords.insert(hitKey);
                        const Engine::f32 shieldRaw = attacker.Combat.BaseAttackPower * hb.DamageMultiplier * clampedExtra;
                        const bool isCrit = (hb.DamageMultiplier >= cfg.HeavyHitMultiplierThreshold) ||
                                            (extraDamageMultiplier >= cfg.HeavyExtraMultiplierThreshold);
                        ApplyShieldDamage(
                            attacker, target, shieldRaw, contactPoint, isCrit,
                            camera, ParticlePass, audioManager, battleRecord);
                        if (attacker.Combat.Team == Engine::Scene::CombatTeam::Player && outEnemyHitsLanded)
                        {
                            ++(*outEnemyHitsLanded);
                        }
                        const Engine::f32 hitStop = std::max(hb.HitStopSeconds, cfg.MinHitStopSec);
                        attacker.Combat.HitStopTimer = std::max(attacker.Combat.HitStopTimer, hitStop);
                    }
                    continue; // Outer shield protects main HP until broken
                }

                if (!CombatHitGeometry::CheckHitBoxVsHurtBox(hb, target, cfg.Physics.ObbHurtBoxPadding, contactPoint))
                {
                    continue;
                }

                m_hitRecords.insert(hitKey);

                if (target.Combat.InvincibleTimer > 0.0f)
                {
                    PushCalloutPopup({ contactPoint.X, contactPoint.Y + 0.45f, contactPoint.Z }, cfg.Callouts.Evade, true);
                    audioManager.PlayCue(cfg.AudioCues.Evade);
                    ENGINE_LOG_INFO("Combat", target.Name + " evaded attack with i-frames!");
                    continue;
                }

                DamagePacket packet{};
                packet.RawDamage = attacker.Combat.BaseAttackPower * hb.DamageMultiplier * clampedExtra;
                packet.DamageMultiplier = hb.DamageMultiplier;
                packet.ExtraDamageMultiplier = extraDamageMultiplier;
                packet.PoiseDamageMultiplier = poiseDamageMultiplier;
                packet.KnockbackForce = hb.KnockbackForce;
                packet.HitStopSec = hb.HitStopSeconds;
                packet.ContactPoint = contactPoint;
                packet.CustomHitVfxPath = hb.HitVfxPath;
                packet.IsCritical = (hb.DamageMultiplier >= cfg.HeavyHitMultiplierThreshold);
                packet.IsUnblockable = hb.IsUnblockable;
                packet.IsDirectAoE = false;
                packet.CanTriggerCounter = true;
                packet.CanTriggerHitReact = true;

                if (ApplyDamageInternal(attacker, target, packet, world, camera, ParticlePass, audioManager, battleRecord))
                {
                    playerWasStruck = true;
                }
                if (attacker.Combat.Team == Engine::Scene::CombatTeam::Player && outEnemyHitsLanded)
                {
                    ++(*outEnemyHitsLanded);
                }
            }
        }

        return playerWasStruck;
    }

    Engine::u32 CombatSystem::ApplyDirectDamage(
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
        BattleRecordSystem* battleRecord)
    {
        if (!target.Active || !target.Combat.IsAlive())
        {
            return 0;
        }
        if (target.Combat.HasActiveOuterShield())
        {
            if (target.Combat.WeakPointActive)
            {
                ApplyShieldDamage(
                    attacker, target, rawDamage, target.Combat.WeakPointPosition, isCritical,
                    camera, ParticlePass, audioManager, battleRecord);
                if (hitStopSec > 0.0f)
                {
                    attacker.Combat.HitStopTimer = std::max(attacker.Combat.HitStopTimer, hitStopSec);
                }
                return 1;
            }
            return 0;
        }

        DamagePacket packet{};
        packet.RawDamage = rawDamage;
        packet.KnockbackForce = knockbackForce;
        packet.HitStopSec = hitStopSec;
        packet.ContactPoint = {
            target.Transform.Position.X,
            target.Transform.Position.Y + target.Combat.HurtBoxHeight * 0.55f,
            target.Transform.Position.Z
        };
        packet.IsCritical = isCritical;
        packet.IsDirectAoE = true;
        packet.CanTriggerCounter = false;
        packet.CanTriggerHitReact = false;

        ApplyDamageInternal(attacker, target, packet, world, camera, ParticlePass, audioManager, battleRecord);
        return 1;
    }

    void CombatSystem::Update(
        Engine::f32 deltaTimeSec,
        Engine::f32 unscaledDeltaTimeSec,
        Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary& meshLibrary)
    {
        if (m_hitRecords.size() > 4096)
        {
            m_hitRecords.clear();
        }

        const auto& cfg = GetConfig();

        if (m_killSlowTimer > 0.0f)
        {
            m_killSlowTimer = std::max(0.0f, m_killSlowTimer - unscaledDeltaTimeSec);
        }
        if (m_aliveEnemyCount > 0)
        {
            m_battleElapsedSeconds += deltaTimeSec;
        }
        if (m_comboResetTimer > 0.0f)
        {
            m_comboResetTimer = std::max(0.0f, m_comboResetTimer - deltaTimeSec);
            if (m_comboResetTimer <= 0.0f)
            {
                m_playerComboCount = 0;
            }
        }

        // 1. Update Damage Popups (unscaled dt keeps popups crisp even during JustDodge / KillSlow)
        {
            std::size_t writeIdx = 0;
            for (std::size_t i = 0; i < m_damagePopups.size(); ++i)
            {
                auto p = m_damagePopups[i];
                p.Age += unscaledDeltaTimeSec;
                p.WorldPosition.Y += unscaledDeltaTimeSec * cfg.PopupRiseSpeed;
                if (p.Age < p.Lifetime)
                {
                    m_damagePopups[writeIdx++] = std::move(p);
                }
            }
            m_damagePopups.resize(writeIdx);
        }

        if (!m_damageDirIndicators.empty())
        {
            std::size_t writeIdx = 0;
            for (std::size_t i = 0; i < m_damageDirIndicators.size(); ++i)
            {
                auto ind = m_damageDirIndicators[i];
                ind.Age += unscaledDeltaTimeSec;
                if (ind.Age < ind.Lifetime)
                {
                    m_damageDirIndicators[writeIdx++] = ind;
                }
            }
            m_damageDirIndicators.resize(writeIdx);
        }

        // 2. Update HitStop, Invincibility, HitFlash, Knockback, and Death poses
        const Engine::f32 flashDur = std::max(0.01f, cfg.HitFlashDurationSec);
        const Engine::f32 deathFallRad = DirectX::XMConvertToRadians(cfg.Physics.DeathFallAngleDeg);

        for (auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.Combat.Enabled)
            {
                continue;
            }

            if (!entity.Combat.HasRecordedSpawnPos)
            {
                entity.Combat.SpawnPosition = entity.Transform.Position;
                entity.Combat.HasRecordedSpawnPos = true;
            }

            // HitStop time scaling (unscaled dt prevents double slowdown with KillSlow/JustDodge)
            if (entity.Combat.HitStopTimer > 0.0f)
            {
                entity.Combat.HitStopTimer = std::max(0.0f, entity.Combat.HitStopTimer - unscaledDeltaTimeSec);
                entity.Animator.TimeScale = (entity.Combat.HitStopTimer > 0.0f) ? cfg.Physics.HitStopTimeScale : 1.0f;
            }
            else
            {
                entity.Animator.TimeScale = 1.0f;
            }

            if (entity.Combat.InvincibleTimer > 0.0f)
            {
                entity.Combat.InvincibleTimer = std::max(0.0f, entity.Combat.InvincibleTimer - unscaledDeltaTimeSec);
            }

            if (entity.Combat.HitFlashTimer > 0.0f)
            {
                entity.Combat.HitFlashTimer = std::max(0.0f, entity.Combat.HitFlashTimer - deltaTimeSec);
                const Engine::f32 intensity = (entity.Combat.HitFlashTimer / flashDur) * cfg.HitFlashPeakIntensity;
                entity.MeshRenderer.EmissiveColor = { intensity, intensity, intensity };
            }
            else
            {
                entity.MeshRenderer.EmissiveColor = { 0.0f, 0.0f, 0.0f };
            }
            entity.MeshRenderer.EmissiveTint = { 1.0f, 1.0f, 1.0f };
            entity.MeshRenderer.EmissiveMapIntensity = cfg.DefaultEmissiveMapIntensity;

            // Knockback integration + static collider resolution
            const Engine::f32 kbSpeedSq =
                entity.Combat.KnockbackVelocity.X * entity.Combat.KnockbackVelocity.X +
                entity.Combat.KnockbackVelocity.Z * entity.Combat.KnockbackVelocity.Z;
            if (kbSpeedSq > 0.001f)
            {
                const Engine::f32 kbStepDt = deltaTimeSec * entity.Animator.TimeScale;
                CharacterBase::MoveHorizontalWithCollision(
                    world,
                    entity,
                    entity.Combat.KnockbackVelocity.X,
                    entity.Combat.KnockbackVelocity.Z,
                    1.0f,
                    kbStepDt);

                const Engine::f32 damping = std::exp(-cfg.Physics.KnockbackDamping * deltaTimeSec);
                entity.Combat.KnockbackVelocity.X *= damping;
                entity.Combat.KnockbackVelocity.Z *= damping;
            }

            // Defeated animation or procedural fall-down pose
            if (entity.Combat.IsDead)
            {
                const auto* deadMesh = entity.MeshRenderer.Enabled
                    ? meshLibrary.GetOrLoad(entity.MeshRenderer.MeshAssetPath)
                    : nullptr;
                const std::string& diedName = !entity.Combat.DiedClipName.empty()
                    ? entity.Combat.DiedClipName
                    : entity.EnemyAI.DiedClipName;
                const auto* diedClip = (deadMesh && !diedName.empty()) ? deadMesh->FindAnimationClip(diedName) : nullptr;
                if (deadMesh && diedClip)
                {
                    if (entity.Animator.ActiveClipName != diedName)
                    {
                        entity.Animator.CrossFadeTo(diedName, 0.10f, false, 0.0f);
                    }
                    entity.Animator.AdvanceTime(deltaTimeSec, diedClip);
                    entity.Animator.EvaluatePose(deadMesh->GetSkeleton(), diedClip);
                }
                else
                {
                    entity.Transform.RotationEuler.X += (deathFallRad - entity.Transform.RotationEuler.X) *
                                                        std::min(1.0f, deltaTimeSec * cfg.Physics.DeathFallBlendSpeed);
                    entity.Transform.Dirty = true;
                }
            }
        }
    }
} // namespace Game
