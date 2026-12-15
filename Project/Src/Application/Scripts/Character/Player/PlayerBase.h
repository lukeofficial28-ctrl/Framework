#pragma once

#include "Application/Scripts/Character/CharacterBase.h"
#include "Application/Scripts/Character/WeaponBase.h"
#include "Application/Scripts/Camera/GameCamera.h"
#include "Engine/Animation/AnimationNotifySystem.h"
#include "Engine/Animation/AnimationStateMachine.h"
#include "Engine/Animation/Skeleton.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/SceneCamera.h"
#include "Engine/Rendering/VFXPassSet.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/ActionLibrary.h"
#include "Engine/Data/GameConfigManager.h"
#include "Engine/Data/MasterDataManager.h"
#include "Engine/Data/PlayerControlsConfig.h"

#include <filesystem>
#include <memory>
#include <string>

namespace Game
{
    class CombatSystem;
    class EnemyAISystem;
    class BattleRecordSystem;

    struct PlayerUpdateParams
    {
        const System::Platform::InputDevice& Input;
        Engine::f32 DeltaTimeSec = 0.0f;
        Engine::f32 UnscaledDeltaTimeSec = 0.0f;
        bool AllowPlayerControl = true;
        bool AllowAttackClick = true;
        bool AllowCameraDrag = true;
        bool EjectCameraActive = false;
        bool ShowDebugHitBoxes = false;
        const Engine::Animation::AnimationClipTimeline& Slash01Timeline;
        const CharacterLibrary& Characters;
        const Engine::Serialization::ActionLibrary& Actions;
        Engine::Scene::World& World;
        Engine::Rendering::MeshLibrary& Meshes;
        Engine::Rendering::SceneCamera& Camera;
        Engine::Rendering::VFXPassSet VfxPasses{};
        Engine::Audio::AudioManager& Audio;
        CombatSystem& Combat;
        const EnemyAISystem& EnemyAI;
        BattleRecordSystem* BattleRecord = nullptr;
    };
    class PlayerBase : public CharacterBase
    {
    public:
        PlayerBase();
        ~PlayerBase() override = default;

        // Data-driven WeaponBase management (Assets/Data/Weapons/*.json)
        void InitializeWeapons(const std::filesystem::path& projectRoot);
        bool EquipWeapon(const std::string& weaponId, Engine::Scene::World& world);
        [[nodiscard]] const WeaponBase* GetEquippedWeapon() const noexcept { return m_equippedWeapon.get(); }
        [[nodiscard]] WeaponLibrary& GetWeaponLibrary() noexcept { return m_weaponLibrary; }
        [[nodiscard]] const WeaponLibrary& GetWeaponLibrary() const noexcept { return m_weaponLibrary; }
        [[nodiscard]] Engine::f32 GetWeaponDamageScale() const noexcept { return m_equippedWeapon ? m_equippedWeapon->GetDamageMultiplier() : 1.0f; }
        [[nodiscard]] Engine::f32 GetWeaponAttackSpeedScale() const noexcept { return m_equippedWeapon ? m_equippedWeapon->GetAttackSpeedMultiplier() : 1.0f; }
        [[nodiscard]] Engine::f32 GetWeaponUltChargeScale() const noexcept { return m_equippedWeapon ? m_equippedWeapon->GetUltChargeMultiplier() : 1.0f; }
        [[nodiscard]] Engine::f32 GetWeaponSwapFlashTimer() const noexcept { return m_weaponSwapFlashTimer; }

        void ApplyPlayerControls(const Engine::Serialization::PlayerControlsData& controls) noexcept
        {
            m_gameCamera.SensitivityX = controls.CameraSensitivity * 0.001f;
            m_gameCamera.SensitivityY = controls.CameraSensitivity * 0.00082f;
            m_gameCamera.InvertX = controls.InvertCameraX;
            m_gameCamera.InvertY = controls.InvertCameraY;
            m_autoSwitchLockOn = controls.AutoSwitchLockOn;
        }
        void SetAutoSwitchLockOn(bool enabled) noexcept { m_autoSwitchLockOn = enabled; }
        [[nodiscard]] bool IsAutoSwitchLockOn() const noexcept { return m_autoSwitchLockOn; }
        [[nodiscard]] bool* GetAutoSwitchLockOnPtr() noexcept { return &m_autoSwitchLockOn; }

        void OnDamaged(Engine::Scene::World& world) override { OnPlayerDamaged(world); }

        void BindConfig(
            const Engine::Serialization::PlayerConfig* playerCfg,
            const Engine::Serialization::CameraConfig* cameraCfg) noexcept
        {
            m_playerConfig = playerCfg;
            m_gameCamera.BindConfig(cameraCfg);
        }

        [[nodiscard]] const Engine::Serialization::PlayerConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::PlayerConfig kDefault{};
            return m_playerConfig ? *m_playerConfig : kDefault;
        }

        void ApplyMasterData(
            const Engine::Serialization::PlayerMasterData& playerData,
            const Engine::Serialization::MasterDataManager& masterDataMgr,
            Engine::Scene::World& world);

        void EnterPlayMode(Engine::Scene::World& world, Engine::Rendering::SceneCamera& camera, bool skipIntro = false);
        void ExitPlayMode();
        void TriggerStandUpIntro(Engine::Scene::World& world);
        void OnPlayerDamaged(Engine::Scene::World& world);

        void Update(const PlayerUpdateParams& params);

        [[nodiscard]] bool IsAttacking() const noexcept { return m_dataActionActive || m_ultActive || m_stateMachine.IsAttacking(); }
        [[nodiscard]] bool IsInIntro() const noexcept { return m_standUpIntroActive; }
        [[nodiscard]] const char* GetCombatStateName() const noexcept;
        [[nodiscard]] Engine::Scene::EntityId GetLockedTargetId() const noexcept { return m_lockedTargetId; }
        [[nodiscard]] bool IsLockedOn() const noexcept { return m_lockedTargetId.IsValid(); }
        [[nodiscard]] Engine::f32 GetUltPoints() const noexcept { return m_ultPoints; }
        [[nodiscard]] bool IsUltReady() const noexcept { return m_ultPoints >= 1.0f; }
        [[nodiscard]] bool IsUltActive() const noexcept { return m_ultActive; }
        [[nodiscard]] bool IsDashing() const noexcept { return m_dataDodgeActive; }
        [[nodiscard]] bool IsSprinting() const noexcept { return m_isSprinting; }
        [[nodiscard]] bool IsPlunging() const noexcept { return m_isPlunging; }
        [[nodiscard]] Engine::f32 GetJustDodgeTimeScale() const noexcept { return (m_justDodgeSlowTimer > 0.0f) ? GetConfig().JustDodgeSlowTimeScale : 1.0f; }
        [[nodiscard]] Engine::f32 GetFlashCounterWindowRatio() const noexcept
        {
            const Engine::f32 win = std::max(0.1f, GetConfig().JustDodgeCounterWindowSec);
            return std::clamp(m_justDodgeCounterTimer / win, 0.0f, 1.0f);
        }
        [[nodiscard]] Engine::i32 GetDodgeCharges() const noexcept { return m_dodgeCharges; }
        [[nodiscard]] Engine::i32 GetMaxDodgeCharges() const noexcept { return std::max(1, GetConfig().DodgeMaxCharges); }
        [[nodiscard]] Engine::f32 GetDodgeChargeRegenRatio() const noexcept
        {
            const Engine::i32 maxC = GetMaxDodgeCharges();
            if (m_dodgeCharges >= maxC) return 1.0f;
            return std::clamp(m_dodgeChargeRegenTimer / std::max(0.05f, GetConfig().DodgeChargeRegenSec), 0.0f, 1.0f);
        }
        [[nodiscard]] Engine::f32 GetPlungeCooldownRemaining() const noexcept { return m_plungeCooldownTimer; }
        [[nodiscard]] Engine::f32 GetPlungeCooldownRatio() const noexcept
        {
            const Engine::f32 cd = std::max(0.1f, GetConfig().PlungeCooldownSec);
            return std::clamp(1.0f - (m_plungeCooldownTimer / cd), 0.0f, 1.0f);
        }

        // Tutorial telemetry & helpers (covers every combat action & attack pattern)
        [[nodiscard]] Engine::i32 ConsumeComboHitStep() noexcept { const Engine::i32 v = m_lastComboHitStep; m_lastComboHitStep = 0; return v; }
        [[nodiscard]] bool ConsumeHeavyAttackHit() noexcept { const bool v = m_tutHeavyHit; m_tutHeavyHit = false; return v; }
        [[nodiscard]] bool ConsumeDashAttackHit() noexcept { const bool v = m_tutDashAttackHit; m_tutDashAttackHit = false; return v; }
        [[nodiscard]] bool ConsumeSwitchSlashTriggered() noexcept { const bool v = m_tutSwitchSlashUsed; m_tutSwitchSlashUsed = false; return v; }
        [[nodiscard]] bool ConsumePlungeImpact() noexcept { const bool v = m_tutPlungeLanded; m_tutPlungeLanded = false; return v; }
        [[nodiscard]] bool ConsumeFlashCounterTriggered() noexcept { const bool v = m_tutFlashCounterUsed; m_tutFlashCounterUsed = false; return v; }
        [[nodiscard]] bool ConsumeSwappedToSpeed() noexcept { const bool v = m_tutSwappedToSpeed; m_tutSwappedToSpeed = false; return v; }
        [[nodiscard]] bool ConsumeSwappedToHeavy() noexcept { const bool v = m_tutSwappedToHeavy; m_tutSwappedToHeavy = false; return v; }
        void ClearTutorialActionFlags() noexcept
        {
            m_lastComboHitStep = 0;
            m_tutHeavyHit = false;
            m_tutDashAttackHit = false;
            m_tutSwitchSlashUsed = false;
            m_tutPlungeLanded = false;
            m_tutFlashCounterUsed = false;
            m_tutSwappedToSpeed = false;
            m_tutSwappedToHeavy = false;
        }
        void ResetPlungeCooldown() noexcept { m_plungeCooldownTimer = 0.0f; }
        [[nodiscard]] Engine::u32 GetJustDodgeCount() const noexcept { return m_justDodgeCount; }
        [[nodiscard]] bool HasUsedUlt() const noexcept { return m_ultUsedThisSession; }
        void ForceFillUlt() noexcept { m_ultPoints = 1.0f; m_ultReadyNotified = true; }

        struct PlayerLightPulse
        {
            System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
            System::Math::Vector3 Color{ 0.25f, 0.88f, 1.0f };
            Engine::f32 Radius = 10.0f;
            Engine::f32 Intensity = 6.0f;
            Engine::f32 DurationSec = 0.25f;
        };

        [[nodiscard]] bool ConsumeJustDodgeJuicePulse() noexcept { const bool v = m_justDodgeJuicePulse; m_justDodgeJuicePulse = false; return v; }
        [[nodiscard]] bool ConsumeFlashCounterJuicePulse() noexcept { const bool v = m_flashCounterJuicePulse; m_flashCounterJuicePulse = false; return v; }
        [[nodiscard]] bool ConsumeUltFinishJuicePulse() noexcept { const bool v = m_ultFinishJuicePulse; m_ultFinishJuicePulse = false; return v; }
        [[nodiscard]] bool ConsumePendingLightPulse(PlayerLightPulse& outPulse) noexcept
        {
            if (!m_hasPendingLightPulse) return false;
            outPulse = m_pendingLightPulse;
            m_hasPendingLightPulse = false;
            return true;
        }

        [[nodiscard]] GameCamera& GetGameCamera() noexcept { return m_gameCamera; }
        [[nodiscard]] const GameCamera& GetGameCamera() const noexcept { return m_gameCamera; }

    private:
        struct FrameContext;

        void ToggleLockOn(Engine::Scene::World& world, Engine::Audio::AudioManager& audioManager);
        void CycleLockOnTarget(Engine::Scene::World& world, int direction, Engine::Audio::AudioManager& audioManager);
        Engine::Scene::EntityId FindBestLockOnTarget(const Engine::Scene::World& world, Engine::f32 maxRange) const noexcept;
        void ApplyStandoffGuard(Engine::Scene::World& world, Engine::Scene::EntityRecord& player, Engine::f32 deltaTimeSec) noexcept;

        bool UpdateStandUpIntro(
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
            Engine::Rendering::HoloRingPass* holoRingPass);

        const Engine::Scene::EntityRecord* UpdateTimersAndLockOn(
            const System::Platform::InputDevice& input,
            Engine::f32 deltaTimeSec,
            Engine::f32 unscaledDeltaTimeSec,
            bool allowPlayerControl,
            bool allowCameraDrag,
            Engine::Scene::EntityRecord& player,
            Engine::Scene::World& world,
            Engine::Audio::AudioManager& audioManager,
            CombatSystem& combatSystem,
            bool& outRmbQuickTapDodge);

        void UpdateDataDrivenPlayer(FrameContext& ctx);
        void UpdateUltExecution(FrameContext& ctx);
        bool TryTriggerUlt(FrameContext& ctx, bool canCancelHitReactForEvade);
        bool TryTriggerDodge(FrameContext& ctx, bool canDashCancelAttack, bool canCancelHitReactForEvade);
        bool TryTriggerAttack(FrameContext& ctx, bool canCancelHitReactForEvade, bool canCancelHitReactForAction);
        void TryTriggerJump(FrameContext& ctx, Engine::f32 activeActionFrame, bool canCancelHitReactForAction);
        bool TryTriggerJustDodge(FrameContext& ctx, const System::Math::Vector3& dashDir);
        void StartDataAction(FrameContext& ctx, const Engine::Animation::ActionAsset& act, const std::string& label, bool isFlashCounter, bool isDashAtk);
        void StartFlashCounter(FrameContext& ctx);
        void UpdateActiveDodge(FrameContext& ctx);
        void UpdateJumpPhysics(FrameContext& ctx);
        void UpdateActiveActionState(FrameContext& ctx, bool clipFinished);
        void ProcessActiveActionNotifies(FrameContext& ctx);
        void UpdateLegacyProceduralPlayer(FrameContext& ctx, const Engine::Animation::AnimationClipTimeline& slash01Timeline);
        void SubmitLockOnRing(const Engine::Scene::EntityRecord& player, const Engine::Scene::EntityRecord* lockedTarget, Engine::Rendering::HoloRingPass* holoRingPass) const;

        // Legacy procedural fallback state machine
        Engine::Animation::AnimationStateMachine m_stateMachine;
        Engine::Animation::AnimationNotifySystem m_notifySystem;
        Engine::Animation::AnimationClipTimeline m_slash02Timeline;
        Engine::Serialization::PlayerMasterData m_masterData{};

        // Data-driven combat/action state
        bool m_dataActionActive = false;
        bool m_dataHitReactActive = false;
        Engine::f32 m_hitReactElapsed = 0.0f;
        bool m_dataDodgeActive = false;
        Engine::f32 m_dataDodgeTimer = 0.0f;
        Engine::f32 m_dataDodgeElapsed = 0.0f;
        Engine::f32 m_dodgeDuration = 0.24f;
        System::Math::Vector3 m_dodgeDirection{ 0.0f, 0.0f, 1.0f };
        bool m_dodgeIsAirborne = false;
        bool m_justDodgeTriggeredThisDodge = false;
        Engine::i32 m_dodgeCharges = 2;
        Engine::f32 m_dodgeChargeRegenTimer = 0.0f;
        Engine::f32 m_dodgeChainGateTimer = 0.0f;
        Engine::i32 m_comboStepIndex = -1;
        bool m_comboNextQueued = false;
        Engine::u32 m_dataAttackSwingId = 0;
        Engine::Animation::ActionAsset m_activeDataAction{};
        std::string m_dataStateLabel = "IDLE";

        // Unscaled real-time input buffers
        Engine::f32 m_dodgeBufferTimer = 0.0f;
        Engine::f32 m_attackBufferTimer = 0.0f;
        Engine::f32 m_heavyBufferTimer = 0.0f;
        Engine::f32 m_jumpBufferTimer = 0.0f;
        Engine::f32 m_ultBufferTimer = 0.0f;

        // Jump physics
        bool m_isJumping = false;
        bool m_isPlunging = false;
        Engine::f32 m_verticalVelocity = 0.0f;
        Engine::f32 m_jumpElapsed = 0.0f;
        Engine::f32 m_plungeCooldownTimer = 0.0f;

        // Just Dodge, Flash Counter & Dash Attack
        Engine::f32 m_justDodgeSlowTimer = 0.0f;
        Engine::f32 m_justDodgeCounterTimer = 0.0f;
        Engine::Scene::EntityId m_justDodgeAttackerId{};
        bool m_isFlashCounterAttack = false;
        bool m_isDashAttack = false;
        bool m_isSwitchSlashAttack = false;
        bool m_isHeavyAttack = false;
        bool m_isSprinting = false;
        bool m_pendingSwitchSlash = false;
        bool m_justDodgeJuicePulse = false;
        bool m_flashCounterJuicePulse = false;
        bool m_ultFinishJuicePulse = false;
        bool m_hasPendingLightPulse = false;
        PlayerLightPulse m_pendingLightPulse{};

        // Per-swing snapshotted weapon stats (prevents mid-swing weapon swap exploits & preserves attack speed)
        Engine::f32 m_activeWeaponDamageScale = 1.0f;
        Engine::f32 m_activeWeaponSpeedScale = 1.0f;
        Engine::f32 m_activeWeaponReachScale = 1.0f;
        Engine::f32 m_activeWeaponPoiseScale = 1.0f;
        Engine::f32 m_activeWeaponUltScale = 1.0f;

        // RMB quick-tap vs hold-to-drag camera disambiguation
        Engine::f32 m_rmbHoldTime = 0.0f;
        Engine::f32 m_rmbDragAccum = 0.0f;
        bool m_rmbWasDown = false;

        // ULT 3-phase execution state
        Engine::f32 m_ultPoints = 0.35f;
        bool m_ultReadyNotified = false;
        bool m_ultActive = false;
        Engine::f32 m_ultTimer = 0.0f;
        Engine::f32 m_ultMultiHitTimer = 0.0f;
        bool m_ultDashStarted = false;
        bool m_ultFinishDone = false;
        System::Math::Vector3 m_ultStartPos{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 m_ultDashDir{ 0.0f, 0.0f, 1.0f };
        Engine::f32 m_ultActualDashDist = 10.5f;

        // Opening Intro & Tutorial Telemetry
        bool m_standUpIntroActive = false;
        Engine::f32 m_standUpIntroTimer = 0.0f;
        bool m_standUpTransitioned = false;
        bool m_standUpIntroSoundPlayed = false;
        Engine::i32 m_lastComboHitStep = 0;
        Engine::u32 m_justDodgeCount = 0;
        bool m_ultUsedThisSession = false;
        bool m_tutHeavyHit = false;
        bool m_tutDashAttackHit = false;
        bool m_tutSwitchSlashUsed = false;
        bool m_tutPlungeLanded = false;
        bool m_tutFlashCounterUsed = false;
        bool m_tutSwappedToSpeed = false;
        bool m_tutSwappedToHeavy = false;

        std::size_t ResolveComboCount(const std::vector<std::string>& fallbackCombos) const noexcept;
        std::string ResolveComboActionId(Engine::i32 stepIndex, const std::vector<std::string>& fallbackCombos) const;

        WeaponLibrary m_weaponLibrary;
        std::unique_ptr<WeaponBase> m_equippedWeapon;
        Engine::f32 m_weaponSwapFlashTimer = 0.0f;
        bool m_autoSwitchLockOn = true;
        Engine::Scene::EntityId m_lockedTargetId{};
        GameCamera m_gameCamera;
        Engine::f32 m_dodgeCooldown = 0.0f;
        Engine::f32 m_ghostCaptureTimer = 0.0f;
        Engine::f32 m_footstepTimer = 0.0f;
        bool m_trailWasEmitting = false;
        const Engine::Serialization::PlayerConfig* m_playerConfig = nullptr;
    };
} // namespace Game
