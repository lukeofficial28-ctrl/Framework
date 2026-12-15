#include "Application/Scripts/Character/Enemies/EnemyStateTreeTasks.h"
#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/Enemies/EnemyAISystem.h"
#include "Application/Scripts/Character/Enemies/EnemyBase.h"
#include "Application/Scripts/Character/Enemies/EnemyRuntimeState.h"
#include "Engine/AI/NavigationSystem.h"
#include "Engine/Data/GameConfigManager.h"
#include "Engine/Scene/World.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace Game
{
    namespace
    {
        using Engine::AI::EStateTreeRunStatus;
        using Engine::AI::IStateTreeTask;
        using Engine::AI::StateTreeContext;
        using Engine::AI::StateTreeTaskDesc;
        using Engine::f32;
        using Engine::u32;

        class MoveToTargetTask final : public IStateTreeTask
        {
        public:
            MoveToTargetTask(f32 speedMult, f32 acceptanceRadius)
                : m_speedMult(speedMult), m_acceptanceRadius(acceptanceRadius) {}

            EStateTreeRunStatus EnterState(StateTreeContext& ctx) override
            {
                if (ctx.OwnerEntity && !ctx.MoveClipName.empty() && ctx.OwnerEntity->Animator.ActiveClipName != ctx.MoveClipName)
                {
                    ctx.OwnerEntity->Animator.CrossFadeTo(ctx.MoveClipName, 0.14f, true, 0.0f);
                }
                return EStateTreeRunStatus::Running;
            }

            EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (!ctx.OwnerEntity || !ctx.TargetEntity || !ctx.World || !userCtx || !userCtx->RuntimeState)
                {
                    return EStateTreeRunStatus::Failed;
                }
                auto& enemy = *ctx.OwnerEntity;
                auto& rtState = *userCtx->RuntimeState;

                const f32 acceptDist = (m_acceptanceRadius > 0.0f)
                    ? m_acceptanceRadius
                    : std::max(1.2f, enemy.EnemyAI.AttackRange * 0.92f);

                if (ctx.DistanceToTarget <= acceptDist)
                {
                    return EStateTreeRunStatus::Succeeded;
                }

                const f32 aiDt = deltaTime * enemy.Animator.TimeScale;
                f32 moveDirX = ctx.DirToTargetX;
                f32 moveDirZ = ctx.DirToTargetZ;

                auto& nav = Engine::AI::NavigationSystem::Instance();
                const bool navReady = enemy.EnemyAI.UseNavMesh && nav.HasNavMesh();
                if (navReady)
                {
                    rtState.Nav.RepathTimer -= aiDt;
                    if (rtState.Nav.RepathTimer <= 0.0f || rtState.Nav.Path.empty())
                    {
                        rtState.Nav.RepathTimer = 0.25f;
                        std::vector<System::Math::Vector3> pathPts;
                        if (nav.FindPath(enemy.Transform.Position, ctx.TargetEntity->Transform.Position, pathPts) && pathPts.size() >= 2)
                        {
                            rtState.Nav.Path = std::move(pathPts);
                            rtState.Nav.WaypointIndex = 1;
                        }
                        else
                        {
                            rtState.Nav.Path.clear();
                            rtState.Nav.WaypointIndex = 0;
                        }
                    }

                    while (rtState.Nav.WaypointIndex < rtState.Nav.Path.size())
                    {
                        const auto& wp = rtState.Nav.Path[rtState.Nav.WaypointIndex];
                        const f32 wdx = wp.X - enemy.Transform.Position.X;
                        const f32 wdz = wp.Z - enemy.Transform.Position.Z;
                        const f32 wDist = std::sqrt(wdx * wdx + wdz * wdz);
                        if (wDist < 0.65f)
                        {
                            ++rtState.Nav.WaypointIndex;
                            continue;
                        }
                        moveDirX = wdx / wDist;
                        moveDirZ = wdz / wDist;
                        break;
                    }
                }

                // Enemy-to-enemy separation steering prevents clumping in multi-enemy / twin-boss encounters
                if (ctx.CombatConfig)
                {
                    f32 sepX = 0.0f, sepZ = 0.0f;
                    for (const auto& other : ctx.World->GetEntities())
                    {
                        if (!other.Active || other.Id == enemy.Id || !other.EnemyAI.Enabled || other.Combat.IsDead) continue;
                        const f32 sdx = enemy.Transform.Position.X - other.Transform.Position.X;
                        const f32 sdz = enemy.Transform.Position.Z - other.Transform.Position.Z;
                        const f32 minSep = enemy.Combat.HurtBoxRadius + other.Combat.HurtBoxRadius + ctx.CombatConfig->SeparationPadding;
                        const f32 dSq = sdx * sdx + sdz * sdz;
                        if (dSq > 1e-4f && dSq < minSep * minSep)
                        {
                            const f32 d = std::sqrt(dSq);
                            const f32 weight = (minSep - d) / std::max(0.1f, minSep);
                            sepX += (sdx / d) * weight;
                            sepZ += (sdz / d) * weight;
                        }
                    }
                    const f32 sepLen = std::hypot(sepX, sepZ);
                    if (sepLen > 0.01f)
                    {
                        const f32 sw = ctx.CombatConfig->SeparationWeight;
                        moveDirX += (sepX / sepLen) * sw;
                        moveDirZ += (sepZ / sepLen) * sw;
                        const f32 mLen = std::hypot(moveDirX, moveDirZ);
                        if (mLen > 1e-4f) { moveDirX /= mLen; moveDirZ /= mLen; }
                    }
                }

                const f32 speedScale = enemy.Combat.IsEnraged ? 1.18f : 1.0f;
                const f32 speed = enemy.EnemyAI.MoveSpeed * std::max(0.1f, m_speedMult) * speedScale;
                if (speed <= 0.01f)
                {
                    if (!ctx.IdleClipName.empty() && enemy.Animator.ActiveClipName != ctx.IdleClipName)
                    {
                        enemy.Animator.CrossFadeTo(ctx.IdleClipName, 0.14f, true, 0.0f);
                    }
                    return EStateTreeRunStatus::Running;
                }
                CharacterBase::MoveHorizontalWithCollision(*ctx.World, enemy, moveDirX, moveDirZ, speed, aiDt);

                if (!ctx.MoveClipName.empty() && enemy.Animator.ActiveClipName != ctx.MoveClipName)
                {
                    enemy.Animator.CrossFadeTo(ctx.MoveClipName, 0.14f, true, 0.0f);
                }
                return EStateTreeRunStatus::Running;
            }

            [[nodiscard]] const char* GetTypeName() const noexcept override { return "MoveToTarget"; }

        private:
            f32 m_speedMult = 1.0f;
            f32 m_acceptanceRadius = 0.0f;
        };

        class StrafeTask final : public IStateTreeTask
        {
        public:
            explicit StrafeTask(f32 speedMult) : m_speedMult(speedMult) {}

            EStateTreeRunStatus EnterState(StateTreeContext& ctx) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (userCtx && userCtx->RuntimeState && userCtx->RuntimeState->Nav.StrafeSignOverride == 0.0f)
                {
                    userCtx->RuntimeState->Nav.StrafeSignOverride =
                        (ctx.OwnerEntity && (ctx.OwnerEntity->Id.Index % 2u == 0u)) ? 1.0f : -1.0f;
                }
                return EStateTreeRunStatus::Running;
            }

            EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (!ctx.OwnerEntity || !ctx.TargetEntity || !ctx.World || !userCtx || !userCtx->RuntimeState)
                {
                    return EStateTreeRunStatus::Failed;
                }
                auto& enemy = *ctx.OwnerEntity;
                auto& rtState = *userCtx->RuntimeState;

                if (!enemy.EnemyAI.CanAttack || ctx.DistanceToTarget <= 0.05f)
                {
                    if (!ctx.IdleClipName.empty() && enemy.Animator.ActiveClipName != ctx.IdleClipName)
                    {
                        enemy.Animator.CrossFadeTo(ctx.IdleClipName, 0.12f, true, 0.0f);
                    }
                    return EStateTreeRunStatus::Running;
                }

                const f32 aiDt = deltaTime * enemy.Animator.TimeScale;
                const f32 strafeSign = (rtState.Nav.StrafeSignOverride != 0.0f) ? rtState.Nav.StrafeSignOverride : 1.0f;
                f32 moveX = -ctx.DirToTargetZ * strafeSign;
                f32 moveZ =  ctx.DirToTargetX * strafeSign;
                f32 circleSpeed = enemy.EnemyAI.MoveSpeed * std::clamp(m_speedMult, 0.15f, 1.2f);

                if (!enemy.Combat.IsBoss && !ctx.HasCombatToken)
                {
                    if (ctx.DistanceToTarget < 3.6f)
                    {
                        moveX -= ctx.DirToTargetX * 0.72f;
                        moveZ -= ctx.DirToTargetZ * 0.72f;
                    }
                    else if (ctx.DistanceToTarget > 5.4f)
                    {
                        moveX += ctx.DirToTargetX * 0.45f;
                        moveZ += ctx.DirToTargetZ * 0.45f;
                    }
                    const f32 mLen = std::hypot(moveX, moveZ);
                    if (mLen > 1e-4f) { moveX /= mLen; moveZ /= mLen; }
                }
                else if (!enemy.Combat.PartnerEntityName.empty() && !ctx.HasCombatToken)
                {
                    if (const auto* partner = ctx.World->FindEntityByName(enemy.Combat.PartnerEntityName);
                        partner && partner->Active && partner->Combat.IsAlive())
                    {
                        const f32 p2pX = partner->Transform.Position.X - ctx.TargetEntity->Transform.Position.X;
                        const f32 p2pZ = partner->Transform.Position.Z - ctx.TargetEntity->Transform.Position.Z;
                        const f32 pLen = std::hypot(p2pX, p2pZ);
                        if (pLen > 0.25f)
                        {
                            const f32 nx = -p2pX / pLen;
                            const f32 nz = -p2pZ / pLen;
                            const f32 flankX = ctx.TargetEntity->Transform.Position.X + (nx * 0.78f - nz * 0.62f * strafeSign) * 4.8f;
                            const f32 flankZ = ctx.TargetEntity->Transform.Position.Z + (nz * 0.78f + nx * 0.62f * strafeSign) * 4.8f;
                            const f32 fdx = flankX - enemy.Transform.Position.X;
                            const f32 fdz = flankZ - enemy.Transform.Position.Z;
                            const f32 fLen = std::hypot(fdx, fdz);
                            if (fLen > 0.8f)
                            {
                                moveX = fdx / fLen;
                                moveZ = fdz / fLen;
                                circleSpeed = enemy.EnemyAI.MoveSpeed * 0.85f;
                            }
                        }
                    }
                }

                const f32 strafeX = moveX;
                const f32 strafeZ = moveZ;

                bool allowStrafe = true;
                auto& nav = Engine::AI::NavigationSystem::Instance();
                if (enemy.EnemyAI.UseNavMesh && nav.HasNavMesh())
                {
                    const System::Math::Vector3 stepTarget{
                        enemy.Transform.Position.X + strafeX * circleSpeed * aiDt * 4.0f,
                        enemy.Transform.Position.Y,
                        enemy.Transform.Position.Z + strafeZ * circleSpeed * aiDt * 4.0f
                    };
                    System::Math::Vector3 hitPt{};
                    bool hitBoundary = false;
                    if (nav.Raycast(enemy.Transform.Position, stepTarget, hitPt, hitBoundary) && hitBoundary)
                    {
                        rtState.Nav.StrafeSignOverride = -strafeSign;
                        allowStrafe = false;
                    }
                }

                if (allowStrafe)
                {
                    const f32 finalCircleSpeed = (!enemy.Combat.PartnerEntityName.empty() && !ctx.HasCombatToken)
                        ? std::min(circleSpeed, enemy.EnemyAI.MoveSpeed * 0.56f)
                        : std::min(circleSpeed, enemy.EnemyAI.MoveSpeed * 0.50f);
                    CharacterBase::MoveHorizontalWithCollision(*ctx.World, enemy, strafeX, strafeZ, finalCircleSpeed, aiDt);
                }

                std::string desiredClip = ctx.MoveClipName;
                if (ctx.OwnerMesh)
                {
                    const auto fwd = enemy.Transform.GetForward();
                    const System::Math::Vector3 right{ fwd.Z, 0.0f, -fwd.X };
                    const f32 dotR = strafeX * right.X + strafeZ * right.Z;
                    const f32 dotF = strafeX * fwd.X + strafeZ * fwd.Z;

                    if (std::abs(dotR) >= std::abs(dotF) * 0.65f)
                    {
                        if (dotR > 0.0f && ctx.OwnerMesh->FindAnimationClip("Walk_R") != nullptr)
                            desiredClip = "Walk_R";
                        else if (dotR <= 0.0f && ctx.OwnerMesh->FindAnimationClip("Walk_L") != nullptr)
                            desiredClip = "Walk_L";
                        else if (ctx.OwnerMesh->FindAnimationClip("Walk_F") != nullptr)
                            desiredClip = "Walk_F";
                    }
                    else if (ctx.OwnerMesh->FindAnimationClip("Walk_F") != nullptr)
                    {
                        desiredClip = "Walk_F";
                    }
                }
                if (!desiredClip.empty() && enemy.Animator.ActiveClipName != desiredClip)
                {
                    enemy.Animator.CrossFadeTo(desiredClip, 0.16f, true, 0.0f);
                }
                return EStateTreeRunStatus::Running;
            }

            [[nodiscard]] const char* GetTypeName() const noexcept override { return "Strafe"; }

        private:
            f32 m_speedMult = 0.58f;
        };

        class RotateToTargetTask final : public IStateTreeTask
        {
        public:
            explicit RotateToTargetTask(f32 turnSpeed) : m_turnSpeed(turnSpeed) {}

            EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override
            {
                if (!ctx.OwnerEntity || !ctx.HasTarget)
                {
                    return EStateTreeRunStatus::Running;
                }
                if (ctx.OwnerEntity->EnemyAI.IsAttacking)
                {
                    return EStateTreeRunStatus::Running;
                }
                const f32 aiDt = deltaTime * ctx.OwnerEntity->Animator.TimeScale;
                if (ctx.DistanceToTarget > 0.05f)
                {
                    const f32 targetYaw = std::atan2(ctx.DirToTargetX, ctx.DirToTargetZ);
                    CharacterBase::RotateTowardYaw(*ctx.OwnerEntity, targetYaw, m_turnSpeed, aiDt);
                }
                return EStateTreeRunStatus::Running;
            }

            [[nodiscard]] const char* GetTypeName() const noexcept override { return "RotateToTarget"; }

        private:
            f32 m_turnSpeed = 8.0f;
        };

        class PlayMontageAndWaitTask final : public IStateTreeTask
        {
        public:
            explicit PlayMontageAndWaitTask(std::string attackStyle) : m_attackStyle(std::move(attackStyle)) {}

            EStateTreeRunStatus EnterState(StateTreeContext& ctx) override
            {
                m_startedAttack = false;
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (!ctx.OwnerEntity || !ctx.TargetEntity || !ctx.OwnerMesh || !ctx.ActionLibrary ||
                    !ctx.CombatConfig || !userCtx || !userCtx->RuntimeState || !userCtx->AISystem)
                {
                    return EStateTreeRunStatus::Failed;
                }
                auto& enemy = *ctx.OwnerEntity;
                auto& rtState = *userCtx->RuntimeState;

                if (!enemy.EnemyAI.CanAttack)
                {
                    return EStateTreeRunStatus::Failed;
                }
                if (!enemy.Combat.IsBoss && !enemy.EnemyAI.ForceAttackNow &&
                    ctx.ActiveAttackerTokens && (*ctx.ActiveAttackerTokens >= 1u))
                {
                    return EStateTreeRunStatus::Failed;
                }

                const u32 styleSalt = (m_attackStyle == "Heavy") ? 7u : 1u;
                const u32 seed = static_cast<u32>(ctx.BattleElapsedSec * 100.0f) + enemy.Id.Index * 13u + enemy.EnemyAI.AttackSwingId * 3u + styleSalt;
                Engine::Animation::ActionAsset picked{};
                const bool found = EnemyAISystem::PickActionForDistance(
                    enemy,
                    ctx.OwnerMesh,
                    *ctx.ActionLibrary,
                    *ctx.CombatConfig,
                    ctx.LiveEditorTimeline,
                    ctx.DistanceToTarget,
                    rtState.LastActionId,
                    seed,
                    picked);

                if (!found)
                {
                    return EStateTreeRunStatus::Failed;
                }

                enemy.EnemyAI.ForceAttackNow = false;
                enemy.EnemyAI.IsAttacking = true;
                enemy.EnemyAI.HasSuperArmor = false;
                bool actionUnblockable = false;
                for (const auto& ev : picked.Timeline.Events)
                {
                    if (ev.Type == Engine::Animation::NotifyTrackType::HitBox && ev.HitBox.IsUnblockable)
                    {
                        actionUnblockable = true;
                        break;
                    }
                }
                enemy.EnemyAI.CurrentAttackUnblockable = actionUnblockable;
                ++enemy.EnemyAI.AttackSwingId;
                if (ctx.ActiveAttackerTokens)
                {
                    ++(*ctx.ActiveAttackerTokens);
                }

                rtState.CurrentAction = picked;
                rtState.ActiveActionId = picked.Id;
                rtState.LastActionId = picked.Id;
                rtState.HasCustomAction = true;
                rtState.PeakWarningFired = false;
                rtState.NotifySystem.ResetState();

                const bool hasWindupClip = !picked.WindupClipName.empty() &&
                                           ctx.OwnerMesh->FindAnimationClip(picked.WindupClipName) != nullptr;
                if (picked.WindupDuration > 0.05f)
                {
                    rtState.Phase = EnemyAttackPhase::Windup;
                    rtState.PhaseTimer = 0.0f;
                    rtState.PhaseDuration = picked.WindupDuration;
                    if (hasWindupClip)
                    {
                        enemy.Animator.CrossFadeTo(picked.WindupClipName, 0.14f, true, 0.0f);
                    }
                }
                else
                {
                    rtState.Phase = EnemyAttackPhase::Active;
                    rtState.PhaseTimer = 0.0f;
                    rtState.PhaseDuration = 0.0f;
                    const std::string activeClip = (ctx.OwnerMesh->FindAnimationClip(picked.ClipName) != nullptr)
                        ? picked.ClipName
                        : CharacterBase::ResolveClipName(ctx.OwnerMesh, { "Attack_1", "Enemy_Attack_01" });
                    enemy.Animator.CrossFadeTo(activeClip, 0.10f, false, 0.0f);
                }

                m_startedAttack = true;
                return EStateTreeRunStatus::Running;
            }

            EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 deltaTime) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (!m_startedAttack || !ctx.OwnerEntity || !ctx.TargetEntity || !ctx.OwnerMesh ||
                    !userCtx || !userCtx->RuntimeState || !userCtx->AISystem)
                {
                    return EStateTreeRunStatus::Failed;
                }
                auto& enemy = *ctx.OwnerEntity;
                auto& rtState = *userCtx->RuntimeState;

                if (!enemy.EnemyAI.IsAttacking || rtState.Phase == EnemyAttackPhase::None)
                {
                    return EStateTreeRunStatus::Succeeded;
                }

                const f32 aiDt = deltaTime * enemy.Animator.TimeScale;
                const f32 dx = ctx.TargetEntity->Transform.Position.X - enemy.Transform.Position.X;
                const f32 dz = ctx.TargetEntity->Transform.Position.Z - enemy.Transform.Position.Z;
                if (ctx.DebugPass)
                {
                    userCtx->AISystem->DriveAttackTelegraphForStateTree(
                        enemy, rtState, *ctx.OwnerMesh, *ctx.TargetEntity, dx, dz, aiDt,
                        ctx.ShowDebugHitBoxes, *ctx.DebugPass);
                }

                return EStateTreeRunStatus::Running;
            }

            void ExitState(StateTreeContext& ctx) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (ctx.OwnerEntity && userCtx && userCtx->RuntimeState && ctx.OwnerEntity->EnemyAI.IsAttacking)
                {
                    if (ctx.IsStaggered || ctx.IsDead)
                    {
                        ctx.OwnerEntity->EnemyAI.IsAttacking = false;
                        ctx.OwnerEntity->EnemyAI.HasSuperArmor = false;
                        userCtx->RuntimeState->Phase = EnemyAttackPhase::None;
                        userCtx->RuntimeState->PhaseTimer = 0.0f;
                    }
                }
                m_startedAttack = false;
            }

            [[nodiscard]] const char* GetTypeName() const noexcept override { return "PlayMontageAndWait"; }

        private:
            std::string m_attackStyle;
            bool m_startedAttack = false;
        };

        class StaggerTask final : public IStateTreeTask
        {
        public:
            EStateTreeRunStatus EnterState(StateTreeContext& ctx) override
            {
                auto* userCtx = ctx.GetUserContext<EnemyStateTreeUserContext>();
                if (ctx.OwnerEntity && userCtx && userCtx->RuntimeState)
                {
                    ctx.OwnerEntity->EnemyAI.IsAttacking = false;
                    ctx.OwnerEntity->EnemyAI.HasSuperArmor = false;
                    userCtx->RuntimeState->Phase = EnemyAttackPhase::None;
                    if (ctx.OwnerEntity->EnemyAI.IsHitReacting)
                    {
                        const std::string hitClip = ctx.OwnerMesh
                            ? CharacterBase::ResolveClipName(ctx.OwnerMesh, { ctx.OwnerEntity->EnemyAI.HitClipName.c_str(), "Hit", "Hit_React" })
                            : ctx.OwnerEntity->EnemyAI.HitClipName;
                        if (!hitClip.empty() && ctx.OwnerEntity->Animator.ActiveClipName != hitClip)
                        {
                            ctx.OwnerEntity->Animator.CrossFadeTo(hitClip, 0.05f, false, 0.0f);
                        }
                    }
                    else if (!ctx.IdleClipName.empty() && ctx.OwnerEntity->Animator.ActiveClipName != ctx.IdleClipName)
                    {
                        ctx.OwnerEntity->Animator.CrossFadeTo(ctx.IdleClipName, 0.15f, true, 0.0f);
                    }
                }
                return EStateTreeRunStatus::Running;
            }

            EStateTreeRunStatus Tick(StateTreeContext& ctx, f32 /*deltaTime*/) override
            {
                if (!ctx.IsStaggered)
                {
                    return EStateTreeRunStatus::Succeeded;
                }
                return EStateTreeRunStatus::Running;
            }

            [[nodiscard]] const char* GetTypeName() const noexcept override { return "Stagger"; }
        };
    } // namespace

    void RegisterEnemyStateTreeTasks()
    {
        static std::once_flag s_once;
        std::call_once(s_once, []()
        {
            Engine::AI::RegisterStateTreeTaskFactory("MoveToTarget", [](const StateTreeTaskDesc& d) {
                return std::make_unique<MoveToTargetTask>(d.SpeedMultiplier, d.AcceptanceRadius);
            });
            Engine::AI::RegisterStateTreeTaskFactory("Strafe", [](const StateTreeTaskDesc& d) {
                return std::make_unique<StrafeTask>(d.SpeedMultiplier);
            });
            Engine::AI::RegisterStateTreeTaskFactory("RotateToTarget", [](const StateTreeTaskDesc& d) {
                return std::make_unique<RotateToTargetTask>(d.TurnSpeed);
            });
            Engine::AI::RegisterStateTreeTaskFactory("PlayMontageAndWait", [](const StateTreeTaskDesc& d) {
                return std::make_unique<PlayMontageAndWaitTask>(d.StringParam);
            });
            Engine::AI::RegisterStateTreeTaskFactory("Stagger", [](const StateTreeTaskDesc&) {
                return std::make_unique<StaggerTask>();
            });
        });
    }
} // namespace Game
