#pragma once

#include "Engine/Animation/Animator.h"
#include "System/Core/CoreTypes.h"

#include <string>

namespace Engine::Animation
{
    enum class CombatAnimState : u8
    {
        Idle = 0,
        Run,
        Slash01,
        Slash02,
        HitReact
    };

    class AnimationStateMachine final
    {
    public:
        void ConfigureCombo(
            const std::string& slash01Clip,
            const std::string& slash02Clip,
            f32 comboWindowStartFrame,
            f32 comboTransitionFrame);

        void Reset(Animator& animator);
        void QueueAttackInput() noexcept;
        void TriggerHitReact(Animator& animator);

        bool Update(
            f32 deltaTimeSec,
            bool isMoving,
            bool clipFinishedThisFrame,
            Animator& animator);

        [[nodiscard]] CombatAnimState GetState() const noexcept { return m_state; }
        [[nodiscard]] bool IsAttacking() const noexcept
        {
            return m_state == CombatAnimState::Slash01 || m_state == CombatAnimState::Slash02;
        }
        [[nodiscard]] bool IsActionLocked() const noexcept
        {
            return IsAttacking() || m_state == CombatAnimState::HitReact;
        }
        [[nodiscard]] u32 GetAttackSwingId() const noexcept { return m_attackSwingId; }
        [[nodiscard]] const char* GetStateName() const noexcept;

    private:
        CombatAnimState m_state = CombatAnimState::Idle;
        f32 m_attackInputBufferTimer = 0.0f;
        u32 m_attackSwingId = 0;

        std::string m_slash01Clip = "Player_Slash_01";
        std::string m_slash02Clip = "Player_Slash_02";
        f32 m_comboWindowStartFrame = 18.0f;
        f32 m_comboTransitionFrame = 30.0f;

        static constexpr f32 kInputBufferWindowSec = 0.35f;
        static constexpr f32 kCrossFadeDurationSec = 0.10f;
    };
} // namespace Engine::Animation
