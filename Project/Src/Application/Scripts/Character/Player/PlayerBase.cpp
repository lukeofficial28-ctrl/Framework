#include "Application/Scripts/Character/Player/PlayerFrameContext.h"
#include "Engine/Physics/CollisionSystem.h"
#include "Engine/Animation/DefaultAnimations.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace Game
{
    PlayerBase::PlayerBase()
    {
        m_slash02Timeline = Engine::Animation::ProceduralAnimationLibrary::CreateDefaultSlash02Timeline();
        m_equippedWeapon = std::make_unique<GreatSwordWeapon>(WeaponDefinition{});
    }

    void PlayerBase::InitializeWeapons(const std::filesystem::path& projectRoot)
    {
        m_weaponLibrary.Initialize(projectRoot);
        m_equippedWeapon = m_weaponLibrary.CreateWeapon("weapon_greatsword");
    }

    bool PlayerBase::EquipWeapon(const std::string& weaponId, Engine::Scene::World& world)
    {
        auto nextWeapon = m_weaponLibrary.CreateWeapon(weaponId);
        if (!nextWeapon)
        {
            return false;
        }
        m_equippedWeapon = std::move(nextWeapon);
        if (auto* player = CharacterBase::FindPlayer(world))
        {
            BindEntity(player->Id);
            m_equippedWeapon->OnEquipped(*player, world);
        }
        ENGINE_LOG_INFO("Player", "Equipped weapon: " + m_equippedWeapon->GetDisplayName() + " (" + m_equippedWeapon->GetWeaponId() + ")");
        return true;
    }

    std::size_t PlayerBase::ResolveComboCount(const std::vector<std::string>& fallbackCombos) const noexcept
    {
        if (m_equippedWeapon && !m_equippedWeapon->GetComboActions().empty())
        {
            return m_equippedWeapon->GetComboActions().size();
        }
        return fallbackCombos.size();
    }

    std::string PlayerBase::ResolveComboActionId(
        Engine::i32 stepIndex,
        const std::vector<std::string>& fallbackCombos) const
    {
        if (m_equippedWeapon)
        {
            return m_equippedWeapon->ResolveComboActionId(stepIndex, fallbackCombos);
        }
        if (fallbackCombos.empty() || stepIndex < 0)
        {
            return {};
        }
        return fallbackCombos[static_cast<std::size_t>(stepIndex) % fallbackCombos.size()];
    }

    void PlayerBase::ApplyMasterData(
        const Engine::Serialization::PlayerMasterData& playerData,
        const Engine::Serialization::MasterDataManager& masterDataMgr,
        Engine::Scene::World& world)
    {
        m_masterData = playerData;

        std::string slash01Clip = "Player_Slash_01";
        std::string slash02Clip = "Player_Slash_02";
        Engine::f32 comboWindowStart = 18.0f;
        Engine::f32 comboTransition = 30.0f;

        for (const auto& route : playerData.ComboRoutes)
        {
            if (route.StateName == "Slash01")
            {
                slash01Clip = route.ClipName;
                comboWindowStart = static_cast<Engine::f32>(route.ComboWindowStartFrame);
                comboTransition = static_cast<Engine::f32>(route.ComboTransitionFrame);
            }
            else if (route.StateName == "Slash02")
            {
                slash02Clip = route.ClipName;
                if (const auto* tl2 = masterDataMgr.FindTimelineByPath(route.TimelinePath))
                {
                    m_slash02Timeline = *tl2;
                }
            }
        }
        m_stateMachine.ConfigureCombo(slash01Clip, slash02Clip, comboWindowStart, comboTransition);

        if (auto* player = CharacterBase::FindPlayer(world))
        {
            if (!CharacterBase::IsExternalModelPath(player->MeshRenderer.MeshAssetPath))
            {
                const Engine::f32 hpRatio = (player->Combat.MaxHP > 0.0f)
                    ? (player->Combat.CurrentHP / player->Combat.MaxHP)
                    : 1.0f;
                player->Combat.MaxHP = playerData.MaxHP;
                player->Combat.CurrentHP = std::clamp(playerData.MaxHP * hpRatio, 0.0f, playerData.MaxHP);
                player->Combat.MaxStamina = playerData.MaxStamina;
                player->Combat.CurrentStamina = std::min(player->Combat.CurrentStamina, playerData.MaxStamina);
                player->Combat.BaseAttackPower = playerData.BaseAttackPower;
            }
        }
    }

    const char* PlayerBase::GetCombatStateName() const noexcept
    {
        if (m_ultActive || m_dataActionActive || m_dataDodgeActive || m_dataHitReactActive || m_isJumping)
        {
            return m_dataStateLabel.c_str();
        }
        return m_stateMachine.GetStateName();
    }

    void PlayerBase::TriggerStandUpIntro(Engine::Scene::World& world)
    {
        auto* player = CharacterBase::FindPlayer(world);
        if (!player) return;

        m_standUpIntroActive = true;
        m_standUpIntroTimer = 0.0f;
        m_standUpTransitioned = false;
        m_standUpIntroSoundPlayed = false;
        m_dataStateLabel = "INTRO";

        const auto& pCfg = GetConfig();
        player->Animator.PlayClip(pCfg.StandUpIntroClipName, false, pCfg.StandUpIntroClipStartSec);
        m_gameCamera.TriggerStandUpIntroMode(
            player->Transform.Position,
            player->Transform.GetForward(),
            pCfg.StandUpIntroHoldSec,
            pCfg.StandUpIntroTransitionSec);
    }

    void PlayerBase::EnterPlayMode(Engine::Scene::World& world, Engine::Rendering::SceneCamera& camera, bool skipIntro)
    {
        const auto& pCfg = GetConfig();

        m_notifySystem.ResetState();
        m_lockedTargetId = {};
        m_dodgeCooldown = 0.0f;
        m_trailWasEmitting = false;
        m_dataActionActive = false;
        m_dataHitReactActive = false;
        m_hitReactElapsed = 0.0f;
        m_dataDodgeActive = false;
        m_dataDodgeTimer = 0.0f;
        m_dataDodgeElapsed = 0.0f;
        m_dodgeDuration = 0.24f;
        m_dodgeDirection = { 0.0f, 0.0f, 1.0f };
        m_dodgeIsAirborne = false;
        m_justDodgeTriggeredThisDodge = false;
        m_dodgeCharges = pCfg.DodgeMaxCharges;
        m_dodgeChargeRegenTimer = 0.0f;
        m_dodgeChainGateTimer = 0.0f;
        m_comboStepIndex = -1;
        m_comboNextQueued = false;
        m_dodgeBufferTimer = 0.0f;
        m_attackBufferTimer = 0.0f;
        m_heavyBufferTimer = 0.0f;
        m_jumpBufferTimer = 0.0f;
        m_ultBufferTimer = 0.0f;
        m_dataStateLabel = "IDLE";

        m_isJumping = false;
        m_isPlunging = false;
        m_verticalVelocity = 0.0f;
        m_jumpElapsed = 0.0f;
        m_plungeCooldownTimer = 0.0f;

        m_justDodgeSlowTimer = 0.0f;
        m_justDodgeCounterTimer = 0.0f;
        m_justDodgeAttackerId = {};
        m_isFlashCounterAttack = false;
        m_weaponSwapFlashTimer = 0.0f;
        m_isDashAttack = false;
        m_isHeavyAttack = false;
        m_isSprinting = false;
        m_pendingSwitchSlash = false;
        m_heavyBufferTimer = 0.0f;
        m_rmbHoldTime = 0.0f;
        m_rmbDragAccum = 0.0f;
        m_rmbWasDown = false;

        m_ultPoints = pCfg.UltInitialPoints;
        m_ultReadyNotified = false;
        m_ultActive = false;
        m_ultTimer = 0.0f;
        m_ultMultiHitTimer = 0.0f;
        m_ultDashStarted = false;
        m_ultFinishDone = false;

        m_standUpIntroActive = false;
        m_standUpIntroTimer = 0.0f;
        m_standUpTransitioned = false;
        m_standUpIntroSoundPlayed = false;
        m_lastComboHitStep = 0;
        m_justDodgeCount = 0;
        m_ultUsedThisSession = false;
        ClearTutorialActionFlags();

        if (auto* player = CharacterBase::FindPlayer(world))
        {
            player->Combat.CurrentStamina = player->Combat.MaxStamina;
            player->Combat.InvincibleTimer = 0.0f;
            if (m_equippedWeapon)
            {
                m_equippedWeapon->OnEquipped(*player, world);
            }
            m_gameCamera.Reset(player->Transform.Position, player->Transform.RotationEuler.Y);

            if (CharacterBase::IsExternalModelPath(player->MeshRenderer.MeshAssetPath))
            {
                if (skipIntro)
                {
                    player->Animator.CrossFadeTo("Idle", 0.0f, true, 0.0f);
                }
                else
                {
                    TriggerStandUpIntro(world);
                }
            }
            else
            {
                m_stateMachine.Reset(player->Animator);
            }

            System::Platform::InputDevice dummyInput{};
            m_gameCamera.Update(dummyInput, 0.0f, 0.0f, false, false, false, player->Transform.Position, nullptr, world, camera);
        }

        ENGINE_LOG_INFO("Game", "Entered Play Mode (WASD Move | Space Jump | Shift/RMB/C Dodge | LMB/J 4-Hit Combo | R ULT | MMB/Q/F Lock-On | Esc Pause | F1-F4 Area Warp).");
    }

    void PlayerBase::ExitPlayMode()
    {
        m_lockedTargetId = {};
        m_notifySystem.ResetState();
        m_trailWasEmitting = false;
        m_dataActionActive = false;
        m_dataHitReactActive = false;
        m_hitReactElapsed = 0.0f;
        m_dataDodgeActive = false;
        m_dodgeIsAirborne = false;
        m_justDodgeTriggeredThisDodge = false;
        m_dodgeCharges = GetConfig().DodgeMaxCharges;
        m_dodgeChargeRegenTimer = 0.0f;
        m_dodgeChainGateTimer = 0.0f;
        m_dodgeBufferTimer = 0.0f;
        m_attackBufferTimer = 0.0f;
        m_heavyBufferTimer = 0.0f;
        m_jumpBufferTimer = 0.0f;
        m_ultBufferTimer = 0.0f;
        m_isJumping = false;
        m_isPlunging = false;
        m_verticalVelocity = 0.0f;
        m_ultActive = false;
        m_standUpIntroActive = false;
        m_standUpIntroSoundPlayed = false;
        m_justDodgeSlowTimer = 0.0f;
        m_justDodgeCounterTimer = 0.0f;
        m_comboStepIndex = -1;
        m_comboNextQueued = false;
        m_gameCamera.StopIntroMode();
        m_gameCamera.StopCinematicOrbit();
        ENGINE_LOG_INFO("Game", "Exited Play Mode (Restored Edit Mode snapshot).");
    }

    void PlayerBase::OnPlayerDamaged(Engine::Scene::World& world)
    {
        if (m_ultActive)
        {
            return;
        }
        if (auto* player = CharacterBase::FindPlayer(world))
        {
            m_notifySystem.ResetState();
            if (CharacterBase::IsExternalModelPath(player->MeshRenderer.MeshAssetPath))
            {
                m_dataActionActive = false;
                m_dataDodgeActive = false;
                m_dodgeIsAirborne = false;
                m_isFlashCounterAttack = false;
                m_isDashAttack = false;
                m_isSwitchSlashAttack = false;
                m_isHeavyAttack = false;
                m_isSprinting = false;
                m_pendingSwitchSlash = false;
                m_comboStepIndex = -1;
                m_comboNextQueued = false;
                m_attackBufferTimer = 0.0f;
                m_heavyBufferTimer = 0.0f;
                m_dataHitReactActive = true;
                m_hitReactElapsed = 0.0f;
                m_dataStateLabel = "HIT";
                const std::string& hitClip = !player->Combat.HitClipName.empty() ? player->Combat.HitClipName : std::string("Hit");
                player->Animator.CrossFadeTo(hitClip, 0.06f, false, 0.0f);
            }
            else
            {
                m_stateMachine.TriggerHitReact(player->Animator);
            }
        }
    }

    Engine::Scene::EntityId PlayerBase::FindBestLockOnTarget(const Engine::Scene::World& world, Engine::f32 maxRange) const noexcept
    {
        const auto* player = CharacterBase::FindPlayer(world);
        if (!player) return {};

        const Engine::f32 camYaw = m_gameCamera.GetYawRadians();
        const Engine::f32 camFwdX = std::sin(camYaw);
        const Engine::f32 camFwdZ = std::cos(camYaw);
        const Engine::f32 maxRangeSq = maxRange * maxRange;

        Engine::f32 bestScore = 1e9f;
        Engine::Scene::EntityId bestId{};
        for (const auto& e : world.GetEntities())
        {
            if (!e.Active || !e.Combat.IsAlive() || e.Combat.Team != Engine::Scene::CombatTeam::Enemy)
            {
                continue;
            }
            const Engine::f32 dx = e.Transform.Position.X - player->Transform.Position.X;
            const Engine::f32 dy = e.Transform.Position.Y - player->Transform.Position.Y;
            const Engine::f32 dz = e.Transform.Position.Z - player->Transform.Position.Z;
            const Engine::f32 distSq = dx * dx + dy * dy + dz * dz;
            if (distSq >= maxRangeSq)
            {
                continue;
            }
            const Engine::f32 dist = std::sqrt(std::max(distSq, 1e-4f));
            const Engine::f32 horizLen = std::hypot(dx, dz);
            Engine::f32 camDot = 0.0f;
            if (horizLen > 1e-3f)
            {
                camDot = (dx / horizLen) * camFwdX + (dz / horizLen) * camFwdZ;
            }
            // Favor enemies near camera center (dot=+1 -> 0.65x distance; dot=-1 behind camera -> 1.85x)
            const Engine::f32 score = dist * (1.25f - 0.60f * camDot);
            if (score < bestScore)
            {
                bestScore = score;
                bestId = e.Id;
            }
        }
        return bestId;
    }

    void PlayerBase::CycleLockOnTarget(Engine::Scene::World& world, int direction, Engine::Audio::AudioManager& audioManager)
    {
        if (!m_lockedTargetId.IsValid() || direction == 0) return;
        const auto* player = CharacterBase::FindPlayer(world);
        if (!player) return;

        const Engine::f32 maxRangeSq = GetConfig().LockOnMaxRange * GetConfig().LockOnMaxRange;
        const Engine::f32 camYaw = m_gameCamera.GetYawRadians();
        const Engine::f32 camRightX = std::cos(camYaw);
        const Engine::f32 camRightZ = -std::sin(camYaw);

        struct Candidate
        {
            Engine::Scene::EntityId Id{};
            Engine::f32 ScreenOrder = 0.0f;
        };
        std::vector<Candidate> candidates;
        candidates.reserve(8);

        for (const auto& e : world.GetEntities())
        {
            if (!e.Active || !e.Combat.IsAlive() || e.Combat.Team != Engine::Scene::CombatTeam::Enemy) continue;
            const Engine::f32 dx = e.Transform.Position.X - player->Transform.Position.X;
            const Engine::f32 dy = e.Transform.Position.Y - player->Transform.Position.Y;
            const Engine::f32 dz = e.Transform.Position.Z - player->Transform.Position.Z;
            if (dx * dx + dy * dy + dz * dz > maxRangeSq) continue;
            const Engine::f32 horiz = std::max(0.1f, std::hypot(dx, dz));
            const Engine::f32 lateral = (dx * camRightX + dz * camRightZ) / horiz;
            candidates.push_back({ e.Id, lateral });
        }
        if (candidates.size() <= 1) return;

        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
        {
            return a.ScreenOrder < b.ScreenOrder;
        });

        std::size_t curIdx = 0;
        for (std::size_t i = 0; i < candidates.size(); ++i)
        {
            if (candidates[i].Id == m_lockedTargetId)
            {
                curIdx = i;
                break;
            }
        }
        const std::size_t n = candidates.size();
        const std::size_t nextIdx = (direction > 0) ? ((curIdx + 1) % n) : ((curIdx + n - 1) % n);
        if (candidates[nextIdx].Id != m_lockedTargetId)
        {
            m_lockedTargetId = candidates[nextIdx].Id;
            audioManager.PlayCue("LockOn");
        }
    }

    void PlayerBase::ApplyStandoffGuard(Engine::Scene::World& world, Engine::Scene::EntityRecord& player, Engine::f32 deltaTimeSec) noexcept
    {
        if (m_ultActive || m_dataDodgeActive) return;

        const auto& pCfg = GetConfig();
        const Engine::f32 pushStep = std::min(1.0f, std::max(0.0f, deltaTimeSec) * 15.0f);
        for (const auto& e : world.GetEntities())
        {
            if (!e.Active || !e.Combat.IsAlive() || e.Combat.Team != Engine::Scene::CombatTeam::Enemy)
            {
                continue;
            }
            if (std::abs(e.Transform.Position.Y - player.Transform.Position.Y) > 1.8f) continue;

            const Engine::f32 dx = player.Transform.Position.X - e.Transform.Position.X;
            const Engine::f32 dz = player.Transform.Position.Z - e.Transform.Position.Z;
            const Engine::f32 distSq = dx * dx + dz * dz;
            const Engine::f32 minDist = player.Combat.HurtBoxRadius + e.Combat.HurtBoxRadius + pCfg.StandoffPadding;
            if (distSq < minDist * minDist)
            {
                const Engine::f32 dist = std::sqrt(std::max(distSq, 1e-6f));
                const Engine::f32 push = std::min((minDist - dist) * pCfg.StandoffPushScale, pCfg.StandoffMaxPush);
                const Engine::f32 nx = (dist > 1e-3f) ? (dx / dist) : 1.0f;
                const Engine::f32 nz = (dist > 1e-3f) ? (dz / dist) : 0.0f;
                CharacterBase::MoveHorizontalWithCollision(world, player, nx, nz, push, pushStep);
            }
        }
    }

    void PlayerBase::ToggleLockOn(Engine::Scene::World& world, Engine::Audio::AudioManager& audioManager)
    {
        if (m_lockedTargetId.IsValid())
        {
            m_lockedTargetId = {};
            audioManager.PlayCue("LockOff");
            ENGINE_LOG_INFO("LockOn", "Target lock-on disengaged.");
            return;
        }

        const auto bestId = FindBestLockOnTarget(world, GetConfig().LockOnMaxRange);
        if (bestId.IsValid())
        {
            m_lockedTargetId = bestId;
            audioManager.PlayCue("LockOn");
            if (const auto* target = world.FindEntity(bestId))
            {
                ENGINE_LOG_INFO("LockOn", "Locked on to target: " + target->Name);
            }
        }
    }

    bool PlayerBase::UpdateStandUpIntro(
        const System::Platform::InputDevice& input,
        Engine::f32 deltaTimeSec,
        Engine::f32 unscaledDeltaTimeSec,
        bool allowPlayerControl,
        bool allowAttackClick,
        bool ejectCameraActive,
        Engine::Scene::EntityRecord& player,
        const Engine::Rendering::GPUMesh* playerMesh,
        Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary& meshLibrary,
        Engine::Rendering::SceneCamera& camera,
        Engine::Audio::AudioManager& audioManager,
        Engine::Rendering::HoloRingPass* holoRingPass)
    {
        if (!m_standUpIntroActive || player.Combat.IsDead)
        {
            return false;
        }

        if (!m_standUpIntroSoundPlayed)
        {
            m_standUpIntroSoundPlayed = true;
            audioManager.PlayCue("IntroActivate");
        }

        const auto& pCfg = GetConfig();
        const Engine::f32 holdSec = std::max(0.05f, pCfg.StandUpIntroHoldSec);
        const Engine::f32 totalSec = std::max(holdSec + 0.1f, holdSec + pCfg.StandUpIntroTransitionSec);

        m_standUpIntroTimer += unscaledDeltaTimeSec;
        if (holoRingPass)
        {
            const Engine::f32 ratio = std::clamp(m_standUpIntroTimer / totalSec, 0.0f, 1.0f);
            const Engine::f32 fade = std::clamp(1.0f - ratio * 0.65f, 0.0f, 1.0f);
            holoRingPass->Submit({
                player.Transform.Position, 1.85f, { 0.18f, 0.88f, 1.00f },
                fade, Engine::Rendering::HoloRingMode::IntroCircle, ratio, 1.95f
            });
        }
        const bool playerWantsSkip = allowPlayerControl && (m_standUpIntroTimer >= pCfg.StandUpIntroSkipMinSec) &&
            (input.IsKeyDown('W') || input.IsKeyDown('A') || input.IsKeyDown('S') || input.IsKeyDown('D') ||
             input.IsKeyTriggered(VK_SPACE) || input.IsKeyTriggered(VK_SHIFT) || input.IsKeyTriggered('Q') ||
             (allowAttackClick && input.IsMouseTriggered(System::Platform::MouseButton::Left)));

        if (m_standUpIntroTimer >= holdSec && !m_standUpTransitioned)
        {
            m_standUpTransitioned = true;
            player.Animator.CrossFadeTo("Idle", 0.38f, true, 0.0f);
        }

        if (playerMesh && playerMesh->GetSkeleton().HasBones())
        {
            const auto* introClip = playerMesh->FindAnimationClip(player.Animator.ActiveClipName);
            if (m_standUpTransitioned)
            {
                player.Animator.AdvanceTime(deltaTimeSec, introClip);
            }
            CharacterBase::SnapToGround(world, meshLibrary, player, deltaTimeSec);
            world.UpdateTransforms();
            player.Animator.EvaluatePose(playerMesh->GetSkeleton(), introClip);
        }

        if (playerWantsSkip || m_standUpIntroTimer >= totalSec)
        {
            m_standUpIntroActive = false;
            m_dataStateLabel = "IDLE";
            m_gameCamera.StopIntroMode();
            if (!m_standUpTransitioned)
            {
                player.Animator.CrossFadeTo("Idle", 0.16f, true, 0.0f);
            }
        }

        if (!ejectCameraActive)
        {
            m_gameCamera.Update(input, deltaTimeSec, unscaledDeltaTimeSec, false, false, false,
                player.Transform.Position, nullptr, world, camera, &meshLibrary);
        }
        return true;
    }

    const Engine::Scene::EntityRecord* PlayerBase::UpdateTimersAndLockOn(
        const System::Platform::InputDevice& input,
        Engine::f32 deltaTimeSec,
        Engine::f32 unscaledDeltaTimeSec,
        bool allowPlayerControl,
        bool allowCameraDrag,
        Engine::Scene::EntityRecord& player,
        Engine::Scene::World& world,
        Engine::Audio::AudioManager& audioManager,
        CombatSystem& combatSystem,
        bool& outRmbQuickTapDodge)
    {
        const auto& pCfg = GetConfig();

        if (m_justDodgeSlowTimer > 0.0f) m_justDodgeSlowTimer = std::max(0.0f, m_justDodgeSlowTimer - unscaledDeltaTimeSec);
        if (m_justDodgeCounterTimer > 0.0f)
        {
            m_justDodgeCounterTimer = std::max(0.0f, m_justDodgeCounterTimer - unscaledDeltaTimeSec);
            if (m_justDodgeCounterTimer <= 0.0f) m_justDodgeAttackerId = {};
        }
        if (m_dodgeCooldown > 0.0f) m_dodgeCooldown = std::max(0.0f, m_dodgeCooldown - unscaledDeltaTimeSec);
        if (m_dodgeChainGateTimer > 0.0f) m_dodgeChainGateTimer = std::max(0.0f, m_dodgeChainGateTimer - unscaledDeltaTimeSec);
        if (m_plungeCooldownTimer > 0.0f) m_plungeCooldownTimer = std::max(0.0f, m_plungeCooldownTimer - deltaTimeSec);

        if (m_dodgeCharges < pCfg.DodgeMaxCharges)
        {
            const Engine::f32 regenSec = std::max(0.05f, pCfg.DodgeChargeRegenSec);
            m_dodgeChargeRegenTimer += unscaledDeltaTimeSec;
            if (m_dodgeChargeRegenTimer >= regenSec)
            {
                m_dodgeChargeRegenTimer -= regenSec;
                ++m_dodgeCharges;
                if (m_dodgeCharges >= pCfg.DodgeMaxCharges) m_dodgeChargeRegenTimer = 0.0f;
            }
        }
        else
        {
            m_dodgeChargeRegenTimer = 0.0f;
        }

        if (m_dodgeBufferTimer > 0.0f)  m_dodgeBufferTimer  = std::max(0.0f, m_dodgeBufferTimer  - unscaledDeltaTimeSec);
        if (m_attackBufferTimer > 0.0f) m_attackBufferTimer = std::max(0.0f, m_attackBufferTimer - unscaledDeltaTimeSec);
        if (m_heavyBufferTimer > 0.0f)  m_heavyBufferTimer  = std::max(0.0f, m_heavyBufferTimer  - unscaledDeltaTimeSec);
        if (m_jumpBufferTimer > 0.0f)   m_jumpBufferTimer   = std::max(0.0f, m_jumpBufferTimer   - unscaledDeltaTimeSec);
        if (m_ultBufferTimer > 0.0f)    m_ultBufferTimer    = std::max(0.0f, m_ultBufferTimer    - unscaledDeltaTimeSec);

        if (!player.Combat.IsDead && !m_ultActive)
        {
            m_ultPoints = std::clamp(m_ultPoints + pCfg.UltPassiveRegenPerSec * deltaTimeSec, 0.0f, 1.0f);
            if (m_ultPoints >= 1.0f && !m_ultReadyNotified)
            {
                m_ultReadyNotified = true;
                audioManager.PlayCue("UltReady");
                combatSystem.PushCalloutPopup(
                    { player.Transform.Position.X, player.Transform.Position.Y + 2.15f, player.Transform.Position.Z },
                    "ULT READY! [R]", true);
            }
        }

        const Engine::Scene::EntityRecord* lockedTarget = m_lockedTargetId.IsValid()
            ? world.FindEntity(m_lockedTargetId)
            : nullptr;
        if (m_lockedTargetId.IsValid() && (!lockedTarget || !lockedTarget->Active || lockedTarget->Combat.IsDead))
        {
            m_lockedTargetId = m_autoSwitchLockOn
                ? FindBestLockOnTarget(world, pCfg.LockOnMaxRange)
                : Engine::Scene::EntityId{};
            lockedTarget = m_lockedTargetId.IsValid() ? world.FindEntity(m_lockedTargetId) : nullptr;
        }

        if (allowPlayerControl &&
            (input.IsActionTriggered("LockOn", 'Q') || input.IsKeyTriggered('F') ||
             (allowCameraDrag && input.IsMouseTriggered(System::Platform::MouseButton::Middle))))
        {
            ToggleLockOn(world, audioManager);
            lockedTarget = m_lockedTargetId.IsValid() ? world.FindEntity(m_lockedTargetId) : nullptr;
        }
        else if (allowPlayerControl && lockedTarget != nullptr)
        {
            const Engine::f32 wheel = allowCameraDrag ? input.GetWheelDelta() : 0.0f;
            if (wheel > 0.05f || input.IsKeyTriggered('X'))
            {
                CycleLockOnTarget(world, 1, audioManager);
                lockedTarget = m_lockedTargetId.IsValid() ? world.FindEntity(m_lockedTargetId) : nullptr;
            }
            else if (wheel < -0.05f || input.IsKeyTriggered('Z'))
            {
                CycleLockOnTarget(world, -1, audioManager);
                lockedTarget = m_lockedTargetId.IsValid() ? world.FindEntity(m_lockedTargetId) : nullptr;
            }
        }

        outRmbQuickTapDodge = false;
        if (allowCameraDrag && (input.IsCursorLocked() || lockedTarget != nullptr))
        {
            if (input.IsMouseTriggered(System::Platform::MouseButton::Right)) outRmbQuickTapDodge = true;
            m_rmbHoldTime = 0.0f;
            m_rmbDragAccum = 0.0f;
            m_rmbWasDown = false;
        }
        else
        {
            const bool rmbDown = allowCameraDrag && input.IsMouseDown(System::Platform::MouseButton::Right);
            if (rmbDown)
            {
                m_rmbHoldTime += unscaledDeltaTimeSec;
                m_rmbDragAccum += std::abs(input.GetMouseDeltaX()) + std::abs(input.GetMouseDeltaY());
                m_rmbWasDown = true;
            }
            else if (m_rmbWasDown)
            {
                if (m_rmbHoldTime <= pCfg.RmbTapMaxSec && m_rmbDragAccum < pCfg.RmbTapMaxDragPx)
                {
                    outRmbQuickTapDodge = true;
                }
                m_rmbHoldTime = 0.0f;
                m_rmbDragAccum = 0.0f;
                m_rmbWasDown = false;
            }
        }

        return lockedTarget;
    }

    void PlayerBase::SubmitLockOnRing(
        const Engine::Scene::EntityRecord& player,
        const Engine::Scene::EntityRecord* lockedTarget,
        Engine::Rendering::HoloRingPass* holoRingPass) const
    {
        if (!holoRingPass || !lockedTarget || player.Combat.IsDead) return;

        const bool isWeakPt = lockedTarget->Combat.WeakPointActive;
        const System::Math::Vector3 ringPos = isWeakPt
            ? System::Math::Vector3{ lockedTarget->Combat.WeakPointPosition.X, player.Transform.Position.Y, lockedTarget->Combat.WeakPointPosition.Z }
            : System::Math::Vector3{ lockedTarget->Transform.Position.X, player.Transform.Position.Y, lockedTarget->Transform.Position.Z };
        holoRingPass->Submit({
            ringPos,
            isWeakPt ? std::max(2.15f, lockedTarget->Combat.WeakPointRadius * 1.15f)
                     : std::max(1.35f, lockedTarget->Combat.HurtBoxRadius * 2.15f),
            isWeakPt ? System::Math::Vector3{ 0.14f, 0.96f, 0.82f }
                     : System::Math::Vector3{ 1.00f, 0.42f, 0.18f },
            0.96f, Engine::Rendering::HoloRingMode::LockOn, 0.0f,
            isWeakPt ? 2.45f : 2.05f
        });
    }

    void PlayerBase::Update(const PlayerUpdateParams& params)
    {
        const auto& input                = params.Input;
        const Engine::f32 deltaTimeSec   = params.DeltaTimeSec;
        const Engine::f32 unscaledDeltaTimeSec = params.UnscaledDeltaTimeSec;
        const bool allowPlayerControl    = params.AllowPlayerControl;
        const bool allowAttackClick      = params.AllowAttackClick;
        const bool allowCameraDrag       = params.AllowCameraDrag;
        const bool ejectCameraActive     = params.EjectCameraActive;
        const bool showDebugHitBoxes     = params.ShowDebugHitBoxes;
        const auto& slash01Timeline      = params.Slash01Timeline;
        const auto& characterLibrary     = params.Characters;
        const auto& actionLibrary        = params.Actions;
        auto& world                      = params.World;
        auto& meshLibrary                = params.Meshes;
        auto& camera                     = params.Camera;
        auto& audioManager               = params.Audio;
        auto& combatSystem               = params.Combat;
        const auto& enemyAISystem        = params.EnemyAI;
        auto* battleRecord               = params.BattleRecord;

        if (!params.VfxPasses.Particle || !params.VfxPasses.Trail || !params.VfxPasses.Debug)
        {
            return;
        }
        auto& ParticlePass               = *params.VfxPasses.Particle;
        auto& TrailPass                  = *params.VfxPasses.Trail;
        auto& DebugPass                  = *params.VfxPasses.Debug;
        auto* holoRingPass               = params.VfxPasses.HoloRing;
        auto* ghostTrailPass             = params.VfxPasses.GhostTrail;
        auto* arcBoltPass                = params.VfxPasses.ArcBolt;
        auto* groundFissurePass          = params.VfxPasses.GroundFissure;
        auto* spatialRiftPass            = params.VfxPasses.SpatialRift;
        auto* auraShellPass              = params.VfxPasses.AuraShell;

        auto* player = CharacterBase::FindPlayer(world);
        if (!player) return;

        const auto* playerMesh = player->MeshRenderer.Enabled
            ? meshLibrary.GetOrLoad(player->MeshRenderer.MeshAssetPath)
            : nullptr;

        if (UpdateStandUpIntro(
                input, deltaTimeSec, unscaledDeltaTimeSec, allowPlayerControl, allowAttackClick,
                ejectCameraActive, *player, playerMesh, world, meshLibrary, camera, audioManager, holoRingPass))
        {
            return;
        }

        bool rmbQuickTapDodge = false;
        const Engine::Scene::EntityRecord* lockedTarget = UpdateTimersAndLockOn(
            input, deltaTimeSec, unscaledDeltaTimeSec, allowPlayerControl, allowCameraDrag,
            *player, world, audioManager, combatSystem, rmbQuickTapDodge);

        // Live Weapon Style Switching ([1] Astral GreatSword / [2] Sever DualBlades)
        if (m_weaponSwapFlashTimer > 0.0f)
        {
            m_weaponSwapFlashTimer = std::max(0.0f, m_weaponSwapFlashTimer - unscaledDeltaTimeSec);
        }
        if (allowPlayerControl && !player->Combat.IsDead && !m_ultActive)
        {
            const std::string currentWeaponId = m_equippedWeapon ? m_equippedWeapon->GetWeaponId() : std::string();
            const char* requestedWeaponId = nullptr;
            if (input.IsKeyTriggered('1') && currentWeaponId != "weapon_greatsword")
            {
                requestedWeaponId = "weapon_greatsword";
            }
            else if (input.IsKeyTriggered('2') && currentWeaponId != "weapon_dualblades")
            {
                requestedWeaponId = "weapon_dualblades";
            }

            if (requestedWeaponId != nullptr && EquipWeapon(requestedWeaponId, world))
            {
                const bool isDual = (std::string(requestedWeaponId) == "weapon_dualblades");
                if (isDual) m_tutSwappedToSpeed = true;
                else        m_tutSwappedToHeavy = true;
                m_weaponSwapFlashTimer = 0.45f;
                audioManager.PlayCue("WeaponSwap", 1.0f, isDual ? 1.12f : 0.88f);
                m_gameCamera.TriggerFovKick(isDual ? 2.4f : -2.2f, 0.16f);
                const System::Math::Vector3 swapCol = isDual
                    ? System::Math::Vector3{ 1.00f, 0.76f, 0.22f }
                    : System::Math::Vector3{ 0.18f, 0.86f, 1.00f };
                if (ghostTrailPass)
                {
                    ghostTrailPass->CaptureEntity(*player, swapCol, 0.34f);
                }
                m_hasPendingLightPulse = true;
                m_pendingLightPulse = {
                    { player->Transform.Position.X, player->Transform.Position.Y + 1.1f, player->Transform.Position.Z },
                    swapCol, 7.5f, 5.2f, 0.24f
                };
                combatSystem.ReplaceCalloutPopup(
                    { player->Transform.Position.X, player->Transform.Position.Y + 2.05f, player->Transform.Position.Z },
                    isDual ? "連撃の構え (高速・ULT↑ / 被ダメ+35%)" : "重撃の構え (高威力・体幹↑ / 被ダメ-15%)",
                    "の構え",
                    false);

                // Trigger Switch Slash combo cancel when swapping weapons inside an active attack's cancel window
                if (m_dataActionActive && !m_isJumping)
                {
                    const auto& tl = m_activeDataAction.Timeline;
                    const Engine::f32 curFrame = player->Animator.GetCurrentFrame(static_cast<Engine::f32>(std::max(1, tl.FrameRate)));
                    if (curFrame >= static_cast<Engine::f32>(std::max(0, tl.Phases.CancelStartFrame - 4)))
                    {
                        m_pendingSwitchSlash = true;
                    }
                }
            }
        }
        const CharacterArchetype* playerArch = characterLibrary.FindByModelPath(player->MeshRenderer.MeshAssetPath);
        if (!playerArch && CharacterBase::IsExternalModelPath(player->MeshRenderer.MeshAssetPath))
        {
            playerArch = characterLibrary.FindById("Player");
        }
        const Engine::Animation::CharacterActionSet* playerActionSet = (playerArch && !playerArch->ActionSetId.empty())
            ? actionLibrary.FindActionSet(playerArch->ActionSetId)
            : nullptr;
        const bool useDataDrivenPlayer = (playerArch != nullptr && playerActionSet != nullptr &&
                                          playerMesh != nullptr && playerMesh->GetSkeleton().HasBones() &&
                                          !playerArch->ComboActions.empty());

        FrameContext ctx{
            input, deltaTimeSec, unscaledDeltaTimeSec, allowPlayerControl, allowAttackClick,
            showDebugHitBoxes, rmbQuickTapDodge, m_gameCamera.GetYawRadians(),
            *player, playerMesh, playerArch, playerActionSet, lockedTarget,
            world, meshLibrary, camera, ParticlePass, TrailPass, DebugPass,
            audioManager, combatSystem, enemyAISystem, battleRecord,
            ghostTrailPass, arcBoltPass, groundFissurePass, spatialRiftPass, auraShellPass
        };

        if (!player->Combat.IsDead)
        {
            if (useDataDrivenPlayer)
            {
                UpdateDataDrivenPlayer(ctx);
            }
            else
            {
                UpdateLegacyProceduralPlayer(ctx, slash01Timeline);
            }

            // Skin-Tight Cyber-Hex Nanosuit Scan & Phase-Link (AuraShellPass)
            if (auraShellPass)
            {
                const bool isDualStance = m_equippedWeapon && (m_equippedWeapon->GetWeaponType() == "DualBlades");
                if (m_weaponSwapFlashTimer > 0.0f)
                {
                    Engine::Rendering::AuraShellStyle style{};
                    style.PrimaryColor = isDualStance
                        ? System::Math::Vector3{ 1.00f, 0.74f, 0.18f }
                        : System::Math::Vector3{ 0.14f, 0.88f, 1.00f };
                    style.SecondaryColor = { 0.94f, 0.98f, 1.00f };
                    style.SweepProgress = std::clamp(1.0f - (m_weaponSwapFlashTimer / 0.45f), 0.0f, 1.0f);
                    style.Opacity = 0.88f;
                    style.ExtrudeWidth = 0.0015f;
                    style.FlowSpeed = 3.8f;
                    style.GlowIntensity = 1.65f;
                    auraShellPass->SubmitEntity(*player, style);
                }
                else if (m_ultActive)
                {
                    Engine::Rendering::AuraShellStyle style{};
                    style.PrimaryColor = { 0.16f, 0.90f, 1.00f };
                    style.SecondaryColor = { 1.00f, 0.86f, 0.36f };
                    style.SweepProgress = -1.0f;
                    style.Opacity = 0.82f;
                    style.ExtrudeWidth = 0.0018f;
                    style.FlowSpeed = 6.2f;
                    style.GlowIntensity = 1.85f;
                    auraShellPass->SubmitEntity(*player, style);
                }
                else if (m_isPlunging)
                {
                    Engine::Rendering::AuraShellStyle style{};
                    style.PrimaryColor = isDualStance
                        ? System::Math::Vector3{ 1.00f, 0.76f, 0.22f }
                        : System::Math::Vector3{ 0.16f, 0.90f, 1.00f };
                    style.SecondaryColor = { 0.94f, 0.98f, 1.00f };
                    style.SweepProgress = -1.0f;
                    style.Opacity = 0.72f;
                    style.ExtrudeWidth = 0.0015f;
                    style.FlowSpeed = -6.5f;
                    style.GlowIntensity = 1.60f;
                    auraShellPass->SubmitEntity(*player, style);
                }
                else if (m_justDodgeCounterTimer > 0.0f)
                {
                    const Engine::f32 ratio = GetFlashCounterWindowRatio();
                    Engine::Rendering::AuraShellStyle style{};
                    style.PrimaryColor = { 0.14f, 0.92f, 1.00f };
                    style.SecondaryColor = { 0.94f, 0.99f, 1.00f };
                    style.SweepProgress = -1.0f;
                    style.Opacity = 0.45f + 0.35f * ratio;
                    style.ExtrudeWidth = 0.0015f;
                    style.FlowSpeed = 4.5f;
                    style.GlowIntensity = 1.70f;
                    auraShellPass->SubmitEntity(*player, style);
                }
                else if (combatSystem.GetPlayerComboCount() >= 30u)
                {
                    // Subtle tactical hex-rim shimmer only on grazing edges (keeps dark suit clean!)
                    Engine::Rendering::AuraShellStyle style{};
                    style.PrimaryColor = isDualStance
                        ? System::Math::Vector3{ 1.00f, 0.76f, 0.24f }
                        : System::Math::Vector3{ 0.16f, 0.88f, 1.00f };
                    style.SecondaryColor = { 0.94f, 0.98f, 1.00f };
                    style.SweepProgress = -1.0f;
                    style.Opacity = 0.28f;
                    style.ExtrudeWidth = 0.0012f;
                    style.FlowSpeed = 2.8f;
                    style.GlowIntensity = 1.35f;
                    auraShellPass->SubmitEntity(*player, style);
                }
            }
        }
        else if (m_trailWasEmitting)
        {
            TrailPass.EndCurrentTrail();
            m_trailWasEmitting = false;
        }

        SubmitLockOnRing(*player, lockedTarget, holoRingPass);

        if (ejectCameraActive) return;

        const bool allowCameraOrbit = allowCameraDrag &&
            (input.IsCursorLocked() || input.IsMouseDown(System::Platform::MouseButton::Right));
        m_gameCamera.Update(
            input, deltaTimeSec, unscaledDeltaTimeSec,
            allowCameraOrbit, allowCameraDrag, m_dataDodgeActive || m_isSprinting,
            player->Transform.Position, lockedTarget, world, camera, &meshLibrary);
    }
} // namespace Game