#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Application/Scripts/Character/Enemies/EnemyStateTreeTasks.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Engine/AI/NavigationSystem.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "Engine/Rendering/Passes/ArcBoltPass.h"
#include "Engine/Rendering/Passes/DebugPass.h"
#include "Engine/Rendering/Passes/GroundFissurePass.h"
#include "Engine/Rendering/Passes/HoloRingPass.h"
#include "Engine/Rendering/Passes/ParticlePass.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Game
{
    namespace
    {
        bool IsPlayerOnlyClipName(const std::string& clipName) noexcept
        {
            return clipName == "Player_Slash_01" ||
                   clipName == "Player_Slash_02" ||
                   clipName == "Player_Idle" ||
                   clipName == "Player_Run" ||
                   clipName == "Player_Dodge";
        }

        const Engine::Animation::CharacterActionSet* FindEnemyActionSet(
            const Engine::Scene::EntityRecord& enemy,
            const Engine::Serialization::ActionLibrary& actionLibrary)
        {
            if (!enemy.EnemyAI.ActionSetId.empty())
            {
                if (const auto* byId = actionLibrary.FindActionSet(enemy.EnemyAI.ActionSetId))
                {
                    return byId;
                }
            }
            return actionLibrary.FindActionSetByModelPath(enemy.MeshRenderer.MeshAssetPath);
        }
    } // namespace

    EnemyAISystem::EnemyAISystem()
    {
        m_enemyAttackTimeline = Engine::Animation::ProceduralAnimationLibrary::CreateEnemyAttackTimeline();
    }

    void EnemyAISystem::ApplyMasterData(
        const Engine::Serialization::EnemyMasterData& warriorData,
        const Engine::Animation::AnimationClipTimeline* enemyTimeline,
        Engine::Scene::World& world)
    {
        if (!warriorData.AttackClipName.empty())
        {
            m_enemyAttackClipName = warriorData.AttackClipName;
        }
        if (enemyTimeline)
        {
            m_enemyAttackTimeline = *enemyTimeline;
        }

        for (auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.EnemyAI.Enabled || !entity.EnemyAI.CanAttack)
            {
                continue;
            }
            if (CharacterBase::IsExternalModelPath(entity.MeshRenderer.MeshAssetPath) ||
                entity.EnemyAI.ParticleFormationEnabled ||
                !entity.EnemyAI.ActionSetId.empty())
            {
                continue; // Data-driven CharacterArchetype JSON enemies keep their own JSON stats
            }
            const Engine::f32 hpRatio = (entity.Combat.MaxHP > 0.0f)
                ? (entity.Combat.CurrentHP / entity.Combat.MaxHP)
                : 1.0f;
            entity.Combat.MaxHP = warriorData.MaxHP;
            entity.Combat.CurrentHP = std::clamp(warriorData.MaxHP * hpRatio, 0.0f, warriorData.MaxHP);
            entity.Combat.BaseAttackPower = warriorData.BaseAttackPower;
            entity.EnemyAI.AggroRange = warriorData.AggroRange;
            entity.EnemyAI.AttackRange = warriorData.AttackRange;
            entity.EnemyAI.MoveSpeed = warriorData.MoveSpeed;
            entity.EnemyAI.AttackCooldown = warriorData.AttackCooldown;
        }
    }

    void EnemyAISystem::Reset(Engine::Scene::World& world)
    {
        m_runtimeStates.clear();
        m_enemyActors.clear();
        m_packAttackGraceTimer = 0.0f;
        m_wasNonBossAttacking = false;
        m_twinSyncCooldownTimer = 6.5f;
        m_twinRelayTimer = 0.0f;
        m_twinRelayNextGen = 0;
        const Engine::f32 initCooldown = GetConfig().InitialAttackCooldownSec;

        for (auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.EnemyAI.Enabled)
            {
                continue;
            }

            if (entity.EnemyAI.HoverStationary && entity.Combat.HasRecordedSpawnPos)
            {
                entity.Transform.Position = {
                    entity.Combat.SpawnPosition.X,
                    entity.Combat.SpawnPosition.Y + entity.EnemyAI.HoverHeight,
                    entity.Combat.SpawnPosition.Z
                };
                entity.Transform.Dirty = true;
            }

            entity.EnemyAI.ResetRuntimeState(initCooldown);

            const std::string idleName = !entity.EnemyAI.IdleClipName.empty()
                ? entity.EnemyAI.IdleClipName
                : (CharacterBase::IsExternalModelPath(entity.MeshRenderer.MeshAssetPath) ? "Idle" : "Player_Idle");
            entity.Animator.PlayClip(idleName, true, 0.0f);
        }
    }

    bool EnemyAISystem::PickActionForDistance(
        const Engine::Scene::EntityRecord& enemy,
        const Engine::Rendering::GPUMesh* enemyMesh,
        const Engine::Serialization::ActionLibrary& actionLibrary,
        const Engine::Serialization::CombatConfig& combatCfg,
        const Engine::Animation::AnimationClipTimeline* liveEditorTimeline,
        Engine::f32 distToPlayer,
        const std::string& lastActionId,
        Engine::u32 seed,
        Engine::Animation::ActionAsset& outAction)
    {
        const auto* actionSet = FindEnemyActionSet(enemy, actionLibrary);

        // 1. Live Timeline Editor override (only in TestLab / ActionStudio)
        if (liveEditorTimeline &&
            !liveEditorTimeline->ClipName.empty() &&
            !IsPlayerOnlyClipName(liveEditorTimeline->ClipName) &&
            enemyMesh &&
            enemyMesh->FindAnimationClip(liveEditorTimeline->ClipName) != nullptr)
        {
            outAction = {};
            outAction.Id = liveEditorTimeline->ClipName;
            outAction.DisplayName = liveEditorTimeline->ClipName;
            outAction.ClipName = liveEditorTimeline->ClipName;
            outAction.Timeline = *liveEditorTimeline;
            outAction.PlaybackSpeed = 1.0f;
            outAction.Cooldown = enemy.EnemyAI.AttackCooldown;
            if (actionSet)
            {
                for (const auto& act : actionSet->Actions)
                {
                    if (act.ClipName == liveEditorTimeline->ClipName)
                    {
                        outAction.PlaybackSpeed = std::max(0.2f, act.PlaybackSpeed);
                        outAction.WindupClipName = act.WindupClipName;
                        outAction.WindupDuration = act.WindupDuration;
                        outAction.WindupAnimSpeed = act.WindupAnimSpeed;
                        outAction.WindupTrackingLockSec = act.WindupTrackingLockSec;
                        outAction.RecoveryClipName = act.RecoveryClipName;
                        outAction.RecoveryDuration = act.RecoveryDuration;
                        outAction.RecoveryAnimSpeed = act.RecoveryAnimSpeed;
                        outAction.RecoveryCanCancelByHit = act.RecoveryCanCancelByHit;
                        outAction.SuperArmor = act.SuperArmor;
                        outAction.Cooldown = act.Cooldown;
                        break;
                    }
                }
            }
            return true;
        }

        if (!actionSet || actionSet->Actions.empty())
        {
            return false;
        }

        const bool isEnraged = enemy.Combat.IsEnraged ||
                               ((enemy.Combat.MaxHP > 0.0f) && (enemy.Combat.CurrentHP <= enemy.Combat.MaxHP * combatCfg.EnrageHpRatio));

        std::vector<const Engine::Animation::ActionAsset*> candidates;
        Engine::f32 totalWeight = 0.0f;

        for (const auto& act : actionSet->Actions)
        {
            if (act.EnragedOnly && !isEnraged) continue;
            if (distToPlayer >= act.MinRange - combatCfg.ActionRangeTolerance &&
                distToPlayer <= act.MaxRange + combatCfg.ActionRangeTolerance)
            {
                candidates.push_back(&act);
                Engine::f32 w = std::max(0.1f, act.Weight);
                if (act.Id == lastActionId && actionSet->Actions.size() > 1)
                {
                    w *= combatCfg.RepeatActionWeightPenalty;
                }
                totalWeight += w;
            }
        }

        if (candidates.empty())
        {
            const Engine::Animation::ActionAsset* best = nullptr;
            Engine::f32 bestScore = 1e9f;
            for (const auto& act : actionSet->Actions)
            {
                if (act.EnragedOnly && !isEnraged) continue;
                const Engine::f32 mid = 0.5f * (act.MinRange + act.MaxRange);
                const Engine::f32 score = std::abs(distToPlayer - mid);
                if (score < bestScore)
                {
                    bestScore = score;
                    best = &act;
                }
            }
            outAction = best ? *best : actionSet->Actions.front();
            return true;
        }

        const Engine::u32 hash = (seed * 2654435761u) ^ (enemy.Id.Generation * 2246822519u);
        const Engine::f32 r = (static_cast<Engine::f32>(hash & 0xFFFFu) / 65535.0f) * totalWeight;
        Engine::f32 acc = 0.0f;
        for (const auto* act : candidates)
        {
            Engine::f32 w = std::max(0.1f, act->Weight);
            if (act->Id == lastActionId && actionSet->Actions.size() > 1)
            {
                w *= combatCfg.RepeatActionWeightPenalty;
            }
            acc += w;
            if (r <= acc)
            {
                outAction = *act;
                return true;
            }
        }

        outAction = *candidates.back();
        return true;
    }

    bool EnemyAISystem::CheckJustDodgeWindow(
        const Engine::Scene::World& world,
        const System::Math::Vector3& playerPos,
        Engine::Scene::EntityId& outAttackerId) const noexcept
    {
        outAttackerId = {};
        const auto& cfg = GetConfig();
        Engine::f32 bestDistSq = cfg.JustDodgeDetectRadius * cfg.JustDodgeDetectRadius;

        for (const auto& enemy : world.GetEntities())
        {
            if (!enemy.Active || !enemy.EnemyAI.Enabled || !enemy.EnemyAI.IsAttacking || enemy.Combat.IsDead)
            {
                continue;
            }
            const auto it = m_runtimeStates.find(enemy.Id.Generation);
            if (it == m_runtimeStates.end())
            {
                continue;
            }
            const auto& rt = it->second;
            bool inDangerWindow = false;
            if (rt.CurrentAction.FormationAttack.Enabled)
            {
                if (rt.Phase == EnemyAttackPhase::Active)
                {
                    inDangerWindow = true;
                }
                else if (rt.Phase == EnemyAttackPhase::Windup && rt.PhaseDuration > 0.0f)
                {
                    const Engine::f32 remain = rt.PhaseDuration - rt.PhaseTimer;
                    const Engine::f32 tailSec = std::max(cfg.JustDodgeWindupTailSec, rt.CurrentAction.FormationAttack.JustDodgeFlashLeadSec);
                    if (remain <= tailSec)
                    {
                        inDangerWindow = true;
                    }
                }
            }
            else
            {
                // Compute precise HitBox active time range so Just Dodge triggers right before / during the actual strike,
                // rather than for the entire Active animation clip (which previously stretched up to ~3 seconds).
                Engine::i32 minHitFrame = -1;
                Engine::i32 maxHitEndFrame = -1;
                for (const auto& ev : rt.CurrentAction.Timeline.Events)
                {
                    if (ev.Type == Engine::Animation::NotifyTrackType::HitBox)
                    {
                        if (minHitFrame < 0 || ev.StartFrame < minHitFrame) minHitFrame = ev.StartFrame;
                        if (ev.EndFrame > maxHitEndFrame) maxHitEndFrame = ev.EndFrame;
                    }
                }
                const Engine::f32 fps = static_cast<Engine::f32>(std::max<Engine::i32>(1, rt.CurrentAction.Timeline.FrameRate));
                const Engine::f32 spd = std::max(0.2f, rt.CurrentAction.PlaybackSpeed);
                const Engine::f32 leadSec = std::min(cfg.JustDodgeWindupTailSec, 0.28f);

                if (minHitFrame >= 0 && maxHitEndFrame >= minHitFrame)
                {
                    const Engine::f32 firstHitSec = (static_cast<Engine::f32>(minHitFrame) / fps) / spd;
                    const Engine::f32 lastHitEndSec = (static_cast<Engine::f32>(maxHitEndFrame) / fps) / spd;
                    if (rt.Phase == EnemyAttackPhase::Active)
                    {
                        inDangerWindow = (rt.PhaseTimer >= (firstHitSec - leadSec)) &&
                                         (rt.PhaseTimer <= (lastHitEndSec + 0.06f));
                    }
                    else if (rt.Phase == EnemyAttackPhase::Windup && rt.PhaseDuration > 0.0f)
                    {
                        const Engine::f32 timeToFirstHit = (rt.PhaseDuration - rt.PhaseTimer) + firstHitSec;
                        inDangerWindow = (timeToFirstHit <= leadSec);
                    }
                }
                else
                {
                    if (rt.Phase == EnemyAttackPhase::Active)
                    {
                        inDangerWindow = true;
                    }
                    else if (rt.Phase == EnemyAttackPhase::Windup && rt.PhaseDuration > 0.0f)
                    {
                        inDangerWindow = ((rt.PhaseDuration - rt.PhaseTimer) <= leadSec);
                    }
                }
            }
            if (!inDangerWindow)
            {
                continue;
            }

            Engine::f32 distSq = (enemy.Transform.Position.X - playerPos.X) * (enemy.Transform.Position.X - playerPos.X) +
                                 (enemy.Transform.Position.Z - playerPos.Z) * (enemy.Transform.Position.Z - playerPos.Z);
            if (enemy.EnemyAI.ParticleFormationEnabled)
            {
                for (const auto& hc : rt.Formation.ActiveHitCenters)
                {
                    const Engine::f32 hdx = hc.X - playerPos.X;
                    const Engine::f32 hdz = hc.Z - playerPos.Z;
                    distSq = std::min(distSq, hdx * hdx + hdz * hdz);
                }
                const Engine::f32 wdx = rt.Formation.HandWorldPos.X - playerPos.X;
                const Engine::f32 wdz = rt.Formation.HandWorldPos.Z - playerPos.Z;
                distSq = std::min(distSq, wdx * wdx + wdz * wdz);
            }
            if (distSq <= bestDistSq)
            {
                bestDistSq = distSq;
                outAttackerId = enemy.Id;
            }
        }
        return outAttackerId.IsValid();
    }

    bool EnemyAISystem::IsEnemyInRecovery(Engine::u32 enemyGen) const noexcept
    {
        const auto it = m_runtimeStates.find(enemyGen);
        return (it != m_runtimeStates.end() && it->second.Phase == EnemyAttackPhase::Recovery);
    }

    bool EnemyAISystem::IsEnemyInLockedRecovery(Engine::u32 enemyGen) const noexcept
    {
        const auto it = m_runtimeStates.find(enemyGen);
        return (it != m_runtimeStates.end() &&
                it->second.Phase == EnemyAttackPhase::Recovery &&
                !it->second.CurrentAction.RecoveryCanCancelByHit);
    }

    void EnemyAISystem::OnEnemyInterrupted(Engine::Scene::EntityRecord& enemy)
    {
        if (auto it = m_runtimeStates.find(enemy.Id.Generation); it != m_runtimeStates.end())
        {
            it->second.Phase = EnemyAttackPhase::None;
            it->second.NotifySystem.ResetState();
        }
        if (auto actorIt = m_enemyActors.find(enemy.Id.Generation); actorIt != m_enemyActors.end())
        {
            actorIt->second.SendStateTreeEvent("OnStaggered");
        }
    }

    void EnemyAISystem::OnEnemyShieldBroken(
        Engine::Scene::EntityRecord& enemy,
        Engine::Rendering::SceneCamera& camera,
        Engine::Rendering::ParticlePass& /*ParticlePass*/,
        Engine::Audio::AudioManager& /*audioManager*/)
    {
        auto& rt = m_runtimeStates[enemy.Id.Generation];
        m_formationController.OnShieldBroken(enemy, rt, camera);
    }

    void EnemyAISystem::OnEnemyDefeated(
        Engine::Scene::EntityRecord& enemy,
        Engine::Rendering::SceneCamera& camera)
    {
        if (auto actorIt = m_enemyActors.find(enemy.Id.Generation); actorIt != m_enemyActors.end())
        {
            actorIt->second.SendStateTreeEvent("OnDeath");
        }
        if (enemy.Combat.CubeDisintegrationOnDeath)
        {
            auto& rt = m_runtimeStates[enemy.Id.Generation];
            m_formationController.OnDefeated(enemy, rt, camera);
        }
    }

    bool EnemyAISystem::UpdateRoarSequence(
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
        Engine::Audio::AudioManager& audioManager)
    {
        const auto& cfg = GetConfig();
        const std::string roarClipName = !enemy.EnemyAI.RoarClipName.empty() ? enemy.EnemyAI.RoarClipName : "Roar";
        if (enemyMesh.FindAnimationClip(roarClipName) == nullptr)
        {
            return false;
        }

        auto applyRoarWindPushback = [&]()
        {
            if (auto* pl = CharacterBase::FindPlayer(world); pl && !pl->Combat.IsDead)
            {
                const Engine::f32 pdx = pl->Transform.Position.X - enemy.Transform.Position.X;
                const Engine::f32 pdz = pl->Transform.Position.Z - enemy.Transform.Position.Z;
                const Engine::f32 pDist = std::hypot(pdx, pdz);
                if (pDist > 0.05f && pDist < 5.0f)
                {
                    const Engine::f32 nx = pdx / pDist;
                    const Engine::f32 nz = pdz / pDist;
                    const Engine::f32 pushSpeed = 12.5f * std::clamp(1.0f - pDist / 5.5f, 0.35f, 1.0f);
                    pl->Combat.KnockbackVelocity.X += nx * pushSpeed;
                    pl->Combat.KnockbackVelocity.Z += nz * pushSpeed;
                }
            }
        };

        const bool isOmegaBoss = (enemy.EnemyAI.ActionSetId == "OmegaCat");
        const System::Math::Vector3 bossRoarCol = isOmegaBoss
            ? System::Math::Vector3{ 0.18f, 0.62f, 1.00f }
            : System::Math::Vector3{ 1.00f, 0.18f, 0.22f };

        if (!enemy.EnemyAI.HasInitialRoared && enemy.EnemyAI.InitialRoarDuration > 0.01f)
        {
            if (!enemy.EnemyAI.IsInitialRoaring)
            {
                enemy.EnemyAI.IsInitialRoaring = true;
                enemy.EnemyAI.RoarTimer = 0.0f;
                enemy.EnemyAI.IsAttacking = false;
                enemy.EnemyAI.HasSuperArmor = true;
                rtState.Phase = EnemyAttackPhase::None;
                CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), 0.0f, aiDt);
                enemy.Animator.CrossFadeTo(roarClipName, 0.10f, false, 0.0f);
                camera.AddShake(0.24f, 0.30f);
                applyRoarWindPushback();
            }
            enemy.EnemyAI.RoarTimer += aiDt;
            if (m_holoRingPass)
            {
                const Engine::f32 prog = std::clamp(enemy.EnemyAI.RoarTimer / std::max(0.1f, enemy.EnemyAI.InitialRoarDuration), 0.0f, 1.0f);
                m_holoRingPass->Submit({
                    enemy.Transform.Position,
                    1.6f + prog * 5.2f,
                    bossRoarCol,
                    (1.0f - prog) * 0.85f,
                    Engine::Rendering::HoloRingMode::IntroCircle,
                    prog,
                    1.90f
                });
            }
            CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), cfg.TurnSpeedRoar, aiDt);
            CharacterBase::SnapToGround(world, meshLibrary, enemy, deltaTimeSec);
            const auto* roarClip = enemyMesh.FindAnimationClip(enemy.Animator.ActiveClipName);
            enemy.Animator.AdvanceTime(deltaTimeSec, roarClip);
            enemy.Animator.EvaluatePose(enemyMesh.GetSkeleton(), roarClip);

            if (enemy.EnemyAI.RoarTimer >= enemy.EnemyAI.InitialRoarDuration)
            {
                enemy.EnemyAI.IsInitialRoaring = false;
                enemy.EnemyAI.HasInitialRoared = true;
                enemy.EnemyAI.HasSuperArmor = false;
                enemy.EnemyAI.RoarTimer = 0.0f;
                if (!idleClipName.empty()) enemy.Animator.CrossFadeTo(idleClipName, 0.14f, true, 0.0f);
            }
            return true;
        }

        if (enemy.EnemyAI.PendingEnrageRoar && !enemy.EnemyAI.IsAttacking && !enemy.EnemyAI.IsHitReacting &&
            !enemy.Combat.IsPoiseBroken && enemy.EnemyAI.EnrageRoarDuration > 0.01f)
        {
            enemy.EnemyAI.PendingEnrageRoar = false;
            enemy.EnemyAI.IsEnrageRoaring = true;
            enemy.EnemyAI.RoarTimer = 0.0f;
            enemy.EnemyAI.HasSuperArmor = true;
            CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), 0.0f, aiDt);
            enemy.Animator.CrossFadeTo(roarClipName, 0.10f, false, 0.0f);

            // Dramatic Enrage Roar shockwave, non-damaging wind pushback, lightning & ground fissure!
            applyRoarWindPushback();
            camera.AddShake(0.42f, 0.45f);
            camera.AddRollKick(isOmegaBoss ? -2.4f : 2.4f, 0.30f);
            audioManager.PlayCue3D("UltFinish", enemy.Transform.Position, 0.85f, 0.84f);
            ParticlePass.SpawnEffect(
                cfg.VfxPlayerCounterBreak,
                { enemy.Transform.Position.X, enemy.Transform.Position.Y + 1.1f, enemy.Transform.Position.Z },
                { 0.0f, 1.0f, 0.0f }, 1.55f);
            if (m_fissurePass)
            {
                m_fissurePass->SpawnFissure(
                    enemy.Transform.Position, 6.4f, 2.2f,
                    bossRoarCol,
                    { 1.00f, 0.72f, 0.22f }, 2.6f);
            }
            if (m_arcBoltPass)
            {
                const System::Math::Vector3 pC{ enemy.Transform.Position.X, enemy.Transform.Position.Y + 1.25f, enemy.Transform.Position.Z };
                for (int b = 0; b < 6; ++b)
                {
                    const Engine::f32 ang = static_cast<Engine::f32>(b) * (2.0f * std::numbers::pi_v<Engine::f32> / 6.0f);
                    m_arcBoltPass->SpawnBolt(
                        pC,
                        { pC.X + std::cos(ang) * 5.2f, pC.Y + 0.4f, pC.Z + std::sin(ang) * 5.2f },
                        bossRoarCol, 0.34f, 0.44f);
                }
            }
        }

        if (enemy.EnemyAI.IsEnrageRoaring)
        {
            enemy.EnemyAI.RoarTimer += aiDt;
            const Engine::f32 prog = std::clamp(enemy.EnemyAI.RoarTimer / std::max(0.1f, enemy.EnemyAI.EnrageRoarDuration), 0.0f, 1.0f);
            if (m_holoRingPass)
            {
                m_holoRingPass->Submit({
                    enemy.Transform.Position,
                    1.8f + prog * 6.5f,
                    bossRoarCol,
                    (1.0f - prog) * 0.95f,
                    Engine::Rendering::HoloRingMode::IntroCircle,
                    prog,
                    2.35f
                });
            }
            const Engine::f32 flash = 0.5f + 0.5f * std::sin(enemy.EnemyAI.RoarTimer * 18.0f);
            enemy.MeshRenderer.EmissiveTint = cfg.RoarEmissiveTint;
            enemy.MeshRenderer.EmissiveMapIntensity = 3.2f + 5.5f * flash;

            CharacterBase::SnapToGround(world, meshLibrary, enemy, deltaTimeSec);
            const auto* roarClip = enemyMesh.FindAnimationClip(enemy.Animator.ActiveClipName);
            enemy.Animator.AdvanceTime(deltaTimeSec, roarClip);
            enemy.Animator.EvaluatePose(enemyMesh.GetSkeleton(), roarClip);

            if (enemy.EnemyAI.RoarTimer >= enemy.EnemyAI.EnrageRoarDuration)
            {
                enemy.EnemyAI.IsEnrageRoaring = false;
                enemy.EnemyAI.HasSuperArmor = false;
                enemy.EnemyAI.RoarTimer = 0.0f;
                if (!idleClipName.empty()) enemy.Animator.CrossFadeTo(idleClipName, 0.14f, true, 0.0f);
            }
            return true;
        }

        return false;
    }

    void EnemyAISystem::UpdateAggroAndLocomotion(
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
        Engine::u32 maxSimultaneousAttackers)
    {
        const auto& cfg = GetConfig();
        auto& nav = Engine::AI::NavigationSystem::Instance();
        const bool navReady = enemy.EnemyAI.UseNavMesh && nav.HasNavMesh();

        bool hasClearNavLine = true;
        if (navReady && dist > 1.25f)
        {
            System::Math::Vector3 hitPt{};
            bool hitBoundary = false;
            if (nav.Raycast(enemy.Transform.Position, player.Transform.Position, hitPt, hitBoundary, { 3.5f, 5.0f, 3.5f }) && hitBoundary)
            {
                hasClearNavLine = false;
            }
        }

        const bool forceAttack = enemy.EnemyAI.ForceAttackNow;
        if (forceAttack ||
            (enemy.EnemyAI.CanAttack && hasClearNavLine && dist <= enemy.EnemyAI.AttackRange &&
             enemy.EnemyAI.CooldownTimer <= 0.0f && activeAttackerTokens < maxSimultaneousAttackers))
        {
            CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), cfg.TurnSpeedChase, aiDt);
            enemy.EnemyAI.ForceAttackNow = false;

            Engine::Animation::ActionAsset chosen{};
            const bool foundAction = PickActionForDistance(
                enemy, &enemyMesh, actionLibrary, cfg, liveEditorTimeline, dist,
                rtState.LastActionId,
                enemy.EnemyAI.AttackSwingId + static_cast<Engine::u32>(battleElapsedSec * 100.0f),
                chosen);

            if (!foundAction)
            {
                chosen.Id = m_enemyAttackClipName;
                chosen.DisplayName = m_enemyAttackClipName;
                chosen.ClipName = CharacterBase::ResolveClipName(&enemyMesh, { m_enemyAttackClipName.c_str(), "Attack_1", "Enemy_Attack_01" });
                chosen.PlaybackSpeed = 1.0f;
                chosen.WindupDuration = 0.75f;
                chosen.Cooldown = enemy.EnemyAI.AttackCooldown;
                chosen.Timeline = m_enemyAttackTimeline;
            }

            rtState.CurrentAction = std::move(chosen);
            rtState.HasCustomAction = true;
            rtState.ActiveActionId = rtState.CurrentAction.Id;
            rtState.LastActionId = rtState.CurrentAction.Id;
            rtState.NotifySystem.ResetState();

            enemy.EnemyAI.IsAttacking = true;
            enemy.EnemyAI.HasSuperArmor = false;
            ++activeAttackerTokens;
            ++enemy.EnemyAI.AttackSwingId;

            bool actionUnblockable = false;
            for (const auto& ev : rtState.CurrentAction.Timeline.Events)
            {
                if (ev.Type == Engine::Animation::NotifyTrackType::HitBox && ev.HitBox.IsUnblockable)
                {
                    actionUnblockable = true;
                    break;
                }
            }
            enemy.EnemyAI.CurrentAttackUnblockable = actionUnblockable;

            const bool hasWindupClip = !rtState.CurrentAction.WindupClipName.empty() &&
                                       enemyMesh.FindAnimationClip(rtState.CurrentAction.WindupClipName) != nullptr;
            if (rtState.CurrentAction.WindupDuration > 0.05f)
            {
                rtState.Phase = EnemyAttackPhase::Windup;
                rtState.PhaseTimer = 0.0f;
                rtState.PhaseDuration = rtState.CurrentAction.WindupDuration;
                if (hasWindupClip)
                {
                    enemy.Animator.CrossFadeTo(rtState.CurrentAction.WindupClipName, 0.14f, true, 0.0f);
                }
            }
            else
            {
                rtState.Phase = EnemyAttackPhase::Active;
                rtState.PhaseTimer = 0.0f;
                rtState.PhaseDuration = 0.0f;
                enemy.EnemyAI.HasSuperArmor = rtState.CurrentAction.SuperArmor;
                const std::string activeClip = (enemyMesh.FindAnimationClip(rtState.CurrentAction.ClipName) != nullptr)
                    ? rtState.CurrentAction.ClipName
                    : CharacterBase::ResolveClipName(&enemyMesh, { "Attack_1", "Enemy_Attack_01" });
                enemy.Animator.CrossFadeTo(activeClip, 0.10f, false, 0.0f);
            }
            return;
        }

        if (enemy.EnemyAI.MoveSpeed > 0.01f && (!hasClearNavLine || dist > enemy.EnemyAI.AttackRange * cfg.ApproachStopRatio))
        {
            Engine::f32 steerX = dx;
            Engine::f32 steerZ = dz;
            bool steeringCorner = false;
            auto& navCache = rtState.Nav;

            if (navReady)
            {
                navCache.RepathTimer = std::max(0.0f, navCache.RepathTimer - aiDt);
                const Engine::f32 goalMovedSq = navCache.HasLastGoal
                    ? ((player.Transform.Position.X - navCache.LastGoal.X) * (player.Transform.Position.X - navCache.LastGoal.X) +
                       (player.Transform.Position.Z - navCache.LastGoal.Z) * (player.Transform.Position.Z - navCache.LastGoal.Z))
                    : 999.0f;

                if (navCache.Path.empty() || navCache.RepathTimer <= 0.0f || goalMovedSq > cfg.NavGoalMoveThresholdSq)
                {
                    std::vector<System::Math::Vector3> newPath;
                    if (nav.FindPath(enemy.Transform.Position, player.Transform.Position, newPath, { 4.0f, 6.0f, 4.0f }))
                    {
                        navCache.Path = std::move(newPath);
                        navCache.WaypointIndex = (navCache.Path.size() > 1u) ? 1u : 0u;
                        navCache.LastGoal = player.Transform.Position;
                        navCache.HasLastGoal = true;
                        navCache.RepathTimer = cfg.NavRepathIntervalSec;
                    }
                    else
                    {
                        navCache.Path.clear();
                        navCache.RepathTimer = cfg.NavFailRepathIntervalSec;
                    }
                }

                while (navCache.WaypointIndex < navCache.Path.size())
                {
                    const auto& wp = navCache.Path[navCache.WaypointIndex];
                    const Engine::f32 wdx = wp.X - enemy.Transform.Position.X;
                    const Engine::f32 wdz = wp.Z - enemy.Transform.Position.Z;
                    const bool isFinal = (navCache.WaypointIndex + 1u >= navCache.Path.size());
                    const Engine::f32 tol = isFinal ? cfg.NavFinalWaypointReachTol : cfg.NavWaypointReachTol;
                    if ((wdx * wdx + wdz * wdz) <= tol * tol && !isFinal)
                    {
                        ++navCache.WaypointIndex;
                    }
                    else
                    {
                        break;
                    }
                }

                if (navCache.WaypointIndex < navCache.Path.size())
                {
                    const auto& wp = navCache.Path[navCache.WaypointIndex];
                    steerX = wp.X - enemy.Transform.Position.X;
                    steerZ = wp.Z - enemy.Transform.Position.Z;
                    steeringCorner = (navCache.WaypointIndex + 1u < navCache.Path.size()) || !hasClearNavLine;

                    if (nav.IsDebugDrawNavMeshEnabled() && nav.IsDebugDrawAgentPathsEnabled())
                    {
                        System::Math::Vector3 prevPt{ enemy.Transform.Position.X, enemy.Transform.Position.Y + 0.25f, enemy.Transform.Position.Z };
                        for (std::size_t wi = navCache.WaypointIndex; wi < navCache.Path.size(); ++wi)
                        {
                            const System::Math::Vector3 curPt{ navCache.Path[wi].X, navCache.Path[wi].Y + 0.25f, navCache.Path[wi].Z };
                            DebugPass.DrawLine(prevPt, curPt, { 0.18f, 1.0f, 0.35f, 0.95f }, false);
                            const bool isGoal = (wi + 1u == navCache.Path.size());
                            DebugPass.DrawSphere(
                                curPt, isGoal ? 0.24f : 0.14f,
                                isGoal ? System::Math::Vector4{ 1.0f, 0.25f, 0.20f, 0.95f } : System::Math::Vector4{ 1.0f, 0.85f, 0.18f, 0.90f },
                                8, false);
                            prevPt = curPt;
                        }
                    }
                }
            }

            const Engine::f32 lookX = steeringCorner ? steerX : dx;
            const Engine::f32 lookZ = steeringCorner ? steerZ : dz;
            if (lookX * lookX + lookZ * lookZ > 1e-4f)
            {
                CharacterBase::RotateTowardYaw(enemy, std::atan2(lookX, lookZ), cfg.TurnSpeedChase, aiDt);
            }

            const Engine::f32 steerLen = std::sqrt(steerX * steerX + steerZ * steerZ);
            const Engine::f32 moveDirX = (steerLen > 1e-4f) ? (steerX / steerLen) : (dx / std::max(dist, 1e-4f));
            const Engine::f32 moveDirZ = (steerLen > 1e-4f) ? (steerZ / steerLen) : (dz / std::max(dist, 1e-4f));

            // Soft enemy-vs-enemy separation steering
            Engine::f32 sepX = 0.0f;
            Engine::f32 sepZ = 0.0f;
            for (const auto& other : world.GetEntities())
            {
                if (!other.Active || other.Id == enemy.Id || !other.EnemyAI.Enabled || other.Combat.IsDead) continue;
                const Engine::f32 ox = enemy.Transform.Position.X - other.Transform.Position.X;
                const Engine::f32 oz = enemy.Transform.Position.Z - other.Transform.Position.Z;
                const Engine::f32 minSep = enemy.Combat.HurtBoxRadius + other.Combat.HurtBoxRadius + cfg.SeparationPadding;
                const Engine::f32 oDistSq = ox * ox + oz * oz;
                if (oDistSq > 1e-4f && oDistSq < minSep * minSep)
                {
                    const Engine::f32 oDist = std::sqrt(oDistSq);
                    const Engine::f32 weight = (minSep - oDist) / minSep;
                    sepX += (ox / oDist) * weight;
                    sepZ += (oz / oDist) * weight;
                }
            }

            Engine::f32 finalX = moveDirX + sepX * cfg.SeparationWeight;
            Engine::f32 finalZ = moveDirZ + sepZ * cfg.SeparationWeight;
            const Engine::f32 finalLen = std::sqrt(finalX * finalX + finalZ * finalZ);
            if (finalLen > 1e-4f) { finalX /= finalLen; finalZ /= finalLen; }
            else { finalX = moveDirX; finalZ = moveDirZ; }

            CharacterBase::MoveHorizontalWithCollision(world, enemy, finalX, finalZ, enemy.EnemyAI.MoveSpeed, aiDt);
            if (!moveClipName.empty() && enemy.Animator.ActiveClipName != moveClipName)
            {
                enemy.Animator.CrossFadeTo(moveClipName, 0.12f, true, 0.0f);
            }
        }
        else if (enemy.EnemyAI.MoveSpeed > 0.01f && dist > cfg.StrafeMinDistance)
        {
            CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), cfg.TurnSpeedChase, aiDt);

            const Engine::f32 invDist = 1.0f / std::max(dist, 1e-4f);
            if (rtState.Nav.StrafeSignOverride == 0.0f)
            {
                rtState.Nav.StrafeSignOverride = ((enemy.Id.Generation % 2u) == 0u) ? 1.0f : -1.0f;
            }
            Engine::f32 strafeX = -dz * invDist * rtState.Nav.StrafeSignOverride;
            Engine::f32 strafeZ = dx * invDist * rtState.Nav.StrafeSignOverride;
            const Engine::f32 circleSpeed = enemy.EnemyAI.MoveSpeed * cfg.StrafeSpeedRatio;
            const System::Math::Vector3 stepTarget{
                enemy.Transform.Position.X + strafeX * circleSpeed * aiDt * 4.0f,
                enemy.Transform.Position.Y,
                enemy.Transform.Position.Z + strafeZ * circleSpeed * aiDt * 4.0f
            };

            bool allowStrafe = true;
            if (navReady)
            {
                System::Math::Vector3 hitPt{};
                bool hitBoundary = false;
                if (nav.Raycast(enemy.Transform.Position, stepTarget, hitPt, hitBoundary) && hitBoundary)
                {
                    rtState.Nav.StrafeSignOverride = -rtState.Nav.StrafeSignOverride;
                    allowStrafe = false;
                }
            }

            if (allowStrafe)
            {
                CharacterBase::MoveHorizontalWithCollision(world, enemy, strafeX, strafeZ, circleSpeed, aiDt);
            }
            if (!moveClipName.empty() && enemy.Animator.ActiveClipName != moveClipName)
            {
                enemy.Animator.CrossFadeTo(moveClipName, 0.14f, true, 0.0f);
            }
        }
        else
        {
            CharacterBase::RotateTowardYaw(enemy, std::atan2(dx, dz), cfg.TurnSpeedChase, aiDt);
            if (!idleClipName.empty() && enemy.Animator.ActiveClipName != idleClipName)
            {
                enemy.Animator.CrossFadeTo(idleClipName, 0.12f, true, 0.0f);
            }
        }
    }

    bool EnemyAISystem::Update(const EnemyAIUpdateParams& params)
    {
        const Engine::f32 deltaTimeSec   = params.DeltaTimeSec;
        auto& world                      = params.World;
        auto& meshLibrary                = params.Meshes;
        auto& camera                     = params.Camera;
        auto& audioManager               = params.Audio;
        const auto& actionLibrary        = params.Actions;
        auto& combatSystem               = params.Combat;
        const auto* liveEditorTimeline   = params.LiveEditorTimeline;
        const bool showDebugHitBoxes     = params.ShowDebugHitBoxes;
        auto* battleRecord               = params.BattleRecord;

        if (!params.VfxPasses.Particle || !params.VfxPasses.Debug)
        {
            return false;
        }
        auto& ParticlePass               = *params.VfxPasses.Particle;
        auto& DebugPass                  = *params.VfxPasses.Debug;

        auto* player = CharacterBase::FindPlayer(world);
        if (!player)
        {
            return false;
        }

        const auto& cfg = GetConfig();
        const Engine::f32 battleElapsedSec = combatSystem.GetBattleElapsedSeconds();
        const Engine::u32 maxSimultaneousAttackers = std::max<Engine::u32>(1u, cfg.MaxSimultaneousAttackers);

        Engine::u32 activeAttackerTokens = 0;
        Engine::u32 activeNonBossAttackers = 0;
        for (const auto& e : world.GetEntities())
        {
            if (e.Active && e.EnemyAI.Enabled && e.EnemyAI.IsAttacking && !e.Combat.IsDead)
            {
                ++activeAttackerTokens;
                if (!e.Combat.IsBoss)
                {
                    ++activeNonBossAttackers;
                }
            }
        }
        if (m_wasNonBossAttacking && activeNonBossAttackers == 0)
        {
            // Pack grace breather after a Cat finishes attacking so the other 3 never chain-stunlock the player
            m_packAttackGraceTimer = 0.65f;
        }
        m_wasNonBossAttacking = (activeNonBossAttackers > 0);
        if (m_packAttackGraceTimer > 0.0f)
        {
            m_packAttackGraceTimer = std::max(0.0f, m_packAttackGraceTimer - deltaTimeSec);
        }

        // Twin-Boss (AlphaCat & OmegaCat) Coordinated Tag-Team Relay & TWIN ASSAULT Resonance!
        if (!player->Combat.IsDead)
        {
            auto* alphaBoss = world.FindEntityByName("Boss_AlphaCat");
            auto* omegaBoss = world.FindEntityByName("Boss_OmegaCat");
            const bool twinsAlive = alphaBoss && omegaBoss &&
                                    alphaBoss->Active && omegaBoss->Active &&
                                    alphaBoss->Combat.IsAlive() && omegaBoss->Combat.IsAlive() &&
                                    !alphaBoss->EnemyAI.IsInitialRoaring && !omegaBoss->EnemyAI.IsInitialRoaring &&
                                    !alphaBoss->EnemyAI.IsEnrageRoaring && !omegaBoss->EnemyAI.IsEnrageRoaring;
            if (twinsAlive)
            {
                // 1. Tag-Team Relay: when one twin enters Recovery after attacking, prime the other for a crisp 0.48s follow-up!
                if (alphaBoss->EnemyAI.CurrentAttackPhase == 3 && !omegaBoss->EnemyAI.IsAttacking && !omegaBoss->Combat.IsPoiseBroken)
                {
                    omegaBoss->EnemyAI.CooldownTimer = std::min(omegaBoss->EnemyAI.CooldownTimer, 0.48f);
                }
                else if (omegaBoss->EnemyAI.CurrentAttackPhase == 3 && !alphaBoss->EnemyAI.IsAttacking && !alphaBoss->Combat.IsPoiseBroken)
                {
                    alphaBoss->EnemyAI.CooldownTimer = std::min(alphaBoss->EnemyAI.CooldownTimer, 0.48f);
                }

                // 2. Timed follow-up trigger from TWIN ASSAULT resonance
                if (m_twinRelayTimer > 0.0f)
                {
                    m_twinRelayTimer -= deltaTimeSec;
                    if (m_twinRelayTimer <= 0.0f)
                    {
                        if (auto* followBoss = (m_twinRelayNextGen == omegaBoss->Id.Generation) ? omegaBoss : alphaBoss;
                            followBoss && !followBoss->EnemyAI.IsAttacking && !followBoss->Combat.IsPoiseBroken)
                        {
                            followBoss->EnemyAI.CooldownTimer = 0.0f;
                            followBoss->EnemyAI.ForceAttackNow = true;
                        }
                        m_twinRelayNextGen = 0;
                    }
                }

                // 3. Periodic TWIN ASSAULT: crimson-azure resonance link between both twins -> staggered 2-beat combo!
                if (!alphaBoss->EnemyAI.IsAttacking && !omegaBoss->EnemyAI.IsAttacking &&
                    !alphaBoss->Combat.IsPoiseBroken && !omegaBoss->Combat.IsPoiseBroken &&
                    m_twinRelayTimer <= 0.0f)
                {
                    m_twinSyncCooldownTimer -= deltaTimeSec;
                    const Engine::f32 dAlpha = std::hypot(
                        player->Transform.Position.X - alphaBoss->Transform.Position.X,
                        player->Transform.Position.Z - alphaBoss->Transform.Position.Z);
                    const Engine::f32 dOmega = std::hypot(
                        player->Transform.Position.X - omegaBoss->Transform.Position.X,
                        player->Transform.Position.Z - omegaBoss->Transform.Position.Z);
                    if (m_twinSyncCooldownTimer <= 0.0f && dAlpha <= 11.5f && dOmega <= 11.5f)
                    {
                        m_twinSyncCooldownTimer = 11.5f;
                        const System::Math::Vector3 pA{ alphaBoss->Transform.Position.X, alphaBoss->Transform.Position.Y + 1.25f, alphaBoss->Transform.Position.Z };
                        const System::Math::Vector3 pO{ omegaBoss->Transform.Position.X, omegaBoss->Transform.Position.Y + 1.25f, omegaBoss->Transform.Position.Z };
                        if (m_arcBoltPass)
                        {
                            m_arcBoltPass->SpawnBolt(pA, pO, { 1.00f, 0.22f, 0.26f }, 0.26f, 0.52f);
                            m_arcBoltPass->SpawnBolt(pO, pA, { 0.22f, 0.68f, 1.00f }, 0.24f, 0.52f);
                        }
                        const System::Math::Vector3 midPos{ (pA.X + pO.X) * 0.5f, std::max(pA.Y, pO.Y) + 0.9f, (pA.Z + pO.Z) * 0.5f };
                        combatSystem.PushCalloutPopup(midPos, "TWIN ASSAULT!", true);
                        audioManager.PlayCue("BossWarning", 0.72f, 1.14f);

                        // Alpha leads fast strike; Omega follows 0.72s later for a fair, thrilling 2-beat Just-Dodge sequence!
                        alphaBoss->EnemyAI.CooldownTimer = 0.0f;
                        alphaBoss->EnemyAI.ForceAttackNow = true;
                        m_twinRelayTimer = 0.72f;
                        m_twinRelayNextGen = omegaBoss->Id.Generation;
                    }
                }
            }
        }

        bool playerWasStruck = false;

        for (auto& enemy : world.GetEntities())
        {
            if (!enemy.Active || !enemy.EnemyAI.Enabled || !enemy.Combat.IsAlive())
            {
                continue;
            }

            // Test Selected Enemy isolation: skip all non-selected enemies when active
            if (m_isolatedTestEnemyId.IsValid() && enemy.Id != m_isolatedTestEnemyId)
            {
                continue;
            }

            // 1. Particle-Formation / Hovering Bosses
            if (enemy.EnemyAI.ParticleFormationEnabled)
            {
                auto& rtState = m_runtimeStates[enemy.Id.Generation];
                if (m_formationController.Update({
                        enemy, rtState, *player, deltaTimeSec, battleElapsedSec, world,
                        camera, params.VfxPasses, audioManager,
                        actionLibrary, combatSystem, battleRecord,
                        activeAttackerTokens, maxSimultaneousAttackers, showDebugHitBoxes }))
                {
                    playerWasStruck = true;
                }
                continue;
            }

            // 2. Standard Skeletal Enemies — Driven by Unreal-Engine-grade StateTreeRunner on EnemyBase
            const auto* enemyMesh = enemy.MeshRenderer.Enabled
                ? meshLibrary.GetOrLoad(enemy.MeshRenderer.MeshAssetPath)
                : nullptr;
            if (!enemyMesh || !enemyMesh->GetSkeleton().HasBones())
            {
                continue;
            }

            auto& rtState = m_runtimeStates[enemy.Id.Generation];
            auto& enemyActor = m_enemyActors[enemy.Id.Generation];
            if (!enemyActor.GetEntityId().IsValid() || enemyActor.GetEntityId() != enemy.Id)
            {
                enemyActor.InitializeFromEntity(enemy);
            }
            if (!enemyActor.GetStateTreeRunner().IsInitialized())
            {
                enemyActor.InitializeStateTree(m_stateTreeLibrary.GetOrLoad(enemyActor.GetStateTreeAssetPath()));
            }

            const std::string idleClipName = CharacterBase::ResolveClipName(enemyMesh, { enemy.EnemyAI.IdleClipName.c_str(), "Idle", "Player_Idle" });
            const std::string moveClipName = CharacterBase::ResolveClipName(enemyMesh, { enemy.EnemyAI.MoveClipName.c_str(), "Run", "Walk_F", "Player_Run", "Idle", "Player_Idle" });

            const Engine::f32 dx = player->Transform.Position.X - enemy.Transform.Position.X;
            const Engine::f32 dz = player->Transform.Position.Z - enemy.Transform.Position.Z;
            const Engine::f32 dist = std::sqrt(dx * dx + dz * dz);

            UpdateEnrageAndPoise(enemy, rtState, deltaTimeSec, battleElapsedSec, world, combatSystem);

            if (enemy.EnemyAI.CooldownTimer > 0.0f)
            {
                const Engine::f32 cdRate = enemy.Combat.IsEnraged ? cfg.EnragedCooldownRate : 1.0f;
                enemy.EnemyAI.CooldownTimer = std::max(0.0f, enemy.EnemyAI.CooldownTimer - deltaTimeSec * cdRate);
            }

            const Engine::f32 aiDt = deltaTimeSec * enemy.Animator.TimeScale;

            if (UpdateRoarSequence(enemy, rtState, *enemyMesh, idleClipName, dx, dz, deltaTimeSec, aiDt, world, meshLibrary, camera, ParticlePass, audioManager))
            {
                continue;
            }

            // Ensure game-specific StateTree tasks are registered before ticking
            RegisterEnemyStateTreeTasks();

            // Build shared StateTreeContext and tick EnemyBase's StateTreeRunner
            EnemyStateTreeUserContext enemyUserCtx{};
            enemyUserCtx.OwnerEnemy = &enemyActor;
            enemyUserCtx.Combat = &combatSystem;
            enemyUserCtx.AISystem = this;
            enemyUserCtx.BattleRecord = battleRecord;
            enemyUserCtx.RuntimeState = &rtState;

            Engine::AI::StateTreeContext stCtx{};
            stCtx.OwnerEntity = &enemy;
            stCtx.TargetEntity = player;
            stCtx.World = &world;
            stCtx.MeshLibrary = &meshLibrary;
            stCtx.OwnerMesh = enemyMesh;
            stCtx.Camera = &camera;
            stCtx.ParticlePass = &ParticlePass;
            stCtx.DebugPass = &DebugPass;
            stCtx.AudioManager = &audioManager;
            stCtx.ActionLibrary = &actionLibrary;
            stCtx.CombatConfig = &cfg;
            stCtx.LiveEditorTimeline = liveEditorTimeline;
            stCtx.UserContext = &enemyUserCtx;

            stCtx.DeltaTime = deltaTimeSec;
            stCtx.BattleElapsedSec = battleElapsedSec;
            stCtx.DistanceToTarget = dist;
            if (dist > 0.001f)
            {
                stCtx.DirToTargetX = dx / dist;
                stCtx.DirToTargetZ = dz / dist;
            }
            stCtx.HasTarget = (!player->Combat.IsDead);
            stCtx.TargetInSight = stCtx.HasTarget && (dist <= enemy.EnemyAI.AggroRange);
            stCtx.OwnerHealthRatio = (enemy.Combat.MaxHP > 0.0f) ? (enemy.Combat.CurrentHP / enemy.Combat.MaxHP) : 0.0f;
            stCtx.AttackCooldownRemaining = enemy.EnemyAI.CooldownTimer;
            stCtx.IsStaggered = enemy.Combat.IsPoiseBroken || enemy.EnemyAI.IsHitReacting;
            stCtx.IsDead = enemy.Combat.IsDead;
            stCtx.CanAttack = enemy.EnemyAI.CanAttack;
            if (!enemy.Combat.IsBoss)
            {
                // Strict 1-attacker pack rule for Cat/mob waves: while 1 attacks, the other 3 hold back & circle
                stCtx.HasCombatToken = enemy.EnemyAI.IsAttacking ||
                    (activeAttackerTokens == 0 && m_packAttackGraceTimer <= 0.0f);
            }
            else
            {
                // Twin-boss coordination: when partner is actively executing an attack, yield token to create alternating tag-team rhythm
                // (except when TWIN ASSAULT deliberately triggers a staggered ForceAttackNow relay!)
                bool partnerCurrentlyAttacking = false;
                if (!enemy.Combat.PartnerEntityName.empty() && !enemy.EnemyAI.IsAttacking && !enemy.EnemyAI.ForceAttackNow)
                {
                    if (const auto* partner = world.FindEntityByName(enemy.Combat.PartnerEntityName);
                        partner && partner->Active && partner->Combat.IsAlive() && partner->EnemyAI.IsAttacking)
                    {
                        partnerCurrentlyAttacking = true;
                    }
                }
                stCtx.HasCombatToken = enemy.EnemyAI.ForceAttackNow ||
                    ((!partnerCurrentlyAttacking) && (activeAttackerTokens < maxSimultaneousAttackers)) ||
                    enemy.EnemyAI.IsAttacking;
            }
            stCtx.ForceAttackNow = enemy.EnemyAI.ForceAttackNow;
            stCtx.ShowDebugHitBoxes = showDebugHitBoxes;
            stCtx.ActiveAttackerTokens = &activeAttackerTokens;
            stCtx.MaxSimultaneousAttackers = maxSimultaneousAttackers;
            stCtx.IdleClipName = idleClipName;
            stCtx.MoveClipName = moveClipName;

            if (stCtx.IsStaggered && enemyActor.GetStateTreeRunner().GetActiveLeafStateId() != "Staggered")
            {
                enemyActor.SendStateTreeEvent("OnStaggered");
            }

            enemyActor.GetStateTreeRunner().Tick(stCtx);
            if (stCtx.PlayerStruckThisFrame)
            {
                playerWasStruck = true;
            }

            CharacterBase::SnapToGround(world, meshLibrary, enemy, deltaTimeSec);

            Engine::f32 animSpeed = 1.0f;
            if (enemy.EnemyAI.IsAttacking && rtState.HasCustomAction)
            {
                switch (rtState.Phase)
                {
                case EnemyAttackPhase::Windup:
                {
                    const Engine::f32 baseWindup = std::max(0.2f, rtState.CurrentAction.WindupAnimSpeed);
                    const Engine::f32 u = (rtState.PhaseDuration > 0.05f)
                        ? std::clamp(rtState.PhaseTimer / rtState.PhaseDuration, 0.0f, 1.0f)
                        : 0.0f;
                    // Physical anticipation coil: decelerate subtly in final 35% of Windup so release pops cleanly
                    const Engine::f32 coilScale = (u > 0.65f) ? (1.0f - 0.36f * ((u - 0.65f) / 0.35f)) : 1.0f;
                    animSpeed = baseWindup * coilScale;
                    break;
                }
                case EnemyAttackPhase::Active:
                {
                    const Engine::f32 baseActive = std::max(0.2f, rtState.CurrentAction.PlaybackSpeed);
                    const auto& ph = rtState.CurrentAction.Timeline.Phases;
                    const Engine::f32 fps = static_cast<Engine::f32>(std::max<Engine::i32>(1, rtState.CurrentAction.Timeline.FrameRate));
                    const Engine::f32 curF = enemy.Animator.GetCurrentFrame(fps);
                    // Snappy strike release during actual swing frames, weighted follow-through after
                    Engine::f32 curveScale = 1.0f;
                    if (ph.ActiveEndFrame > ph.WindupEndFrame)
                    {
                        if (curF >= static_cast<Engine::f32>(ph.WindupEndFrame) && curF <= static_cast<Engine::f32>(ph.ActiveEndFrame))
                        {
                            curveScale = 1.22f;
                        }
                        else if (curF > static_cast<Engine::f32>(ph.ActiveEndFrame))
                        {
                            curveScale = 0.88f;
                        }
                    }
                    animSpeed = baseActive * curveScale;
                    break;
                }
                case EnemyAttackPhase::Recovery:
                {
                    const Engine::f32 baseRecov = std::max(0.2f, rtState.CurrentAction.RecoveryAnimSpeed);
                    const Engine::f32 u = (rtState.PhaseDuration > 0.05f)
                        ? std::clamp(rtState.PhaseTimer / rtState.PhaseDuration, 0.0f, 1.0f)
                        : 0.0f;
                    animSpeed = baseRecov * (0.96f - 0.16f * u);
                    break;
                }
                default: break;
                }
            }
            const auto* clip = enemyMesh->FindAnimationClip(enemy.Animator.ActiveClipName);
            const bool finished = enemy.Animator.AdvanceTime(deltaTimeSec * animSpeed, clip);
            enemy.Animator.EvaluatePose(enemyMesh->GetSkeleton(), clip);

            if (enemy.EnemyAI.IsHitReacting && finished)
            {
                enemy.EnemyAI.IsHitReacting = false;
                if (!idleClipName.empty())
                {
                    enemy.Animator.CrossFadeTo(idleClipName, 0.12f, true, 0.0f);
                }
            }

            if (enemy.EnemyAI.IsAttacking && rtState.HasCustomAction)
            {
                if (AdvanceAttackStateMachine(
                        enemy, rtState, *enemyMesh, idleClipName, finished, aiDt,
                        world, camera, ParticlePass, DebugPass, audioManager,
                        combatSystem, showDebugHitBoxes, battleRecord))
                {
                    playerWasStruck = true;
                }
            }

            MirrorPhaseToComponent(enemy, rtState);
        }

        return playerWasStruck;
    }
} // namespace Game