#include "Engine/Animation/AnimationStateMachine.h"
#include "System/Core/Logger.h"

#include <algorithm>

namespace Engine::Animation
{
    void AnimationStateMachine::ConfigureCombo(
        const std::string& slash01Clip,
        const std::string& slash02Clip,
        f32 comboWindowStartFrame,
        f32 comboTransitionFrame)
    {
        if (!slash01Clip.empty()) m_slash01Clip = slash01Clip;
        if (!slash02Clip.empty()) m_slash02Clip = slash02Clip;
        m_comboWindowStartFrame = std::max(0.0f, comboWindowStartFrame);
        m_comboTransitionFrame = std::max(m_comboWindowStartFrame, comboTransitionFrame);
    }

    void AnimationStateMachine::Reset(Animator& animator)
    {
        m_state = CombatAnimState::Idle;
        m_attackInputBufferTimer = 0.0f;
        animator.Enabled = true;
        animator.PlayClip("Player_Idle", true, 0.0f);
    }

    void AnimationStateMachine::QueueAttackInput() noexcept
    {
        m_attackInputBufferTimer = kInputBufferWindowSec;
    }

    void AnimationStateMachine::TriggerHitReact(Animator& animator)
    {
        m_state = CombatAnimState::HitReact;
        m_attackInputBufferTimer = 0.0f;
        animator.CrossFadeTo("Hit_React", 0.06f, false, 0.0f);
    }

    bool AnimationStateMachine::Update(
        f32 deltaTimeSec,
        bool isMoving,
        bool clipFinishedThisFrame,
        Animator& animator)
    {
        if (m_attackInputBufferTimer > 0.0f)
        {
            m_attackInputBufferTimer = std::max(0.0f, m_attackInputBufferTimer - deltaTimeSec);
        }

        const bool hasBufferedAttack = (m_attackInputBufferTimer > 0.0f);
        bool startedNewSwing = false;

        switch (m_state)
        {
        case CombatAnimState::Idle:
        case CombatAnimState::Run:
            if (hasBufferedAttack)
            {
                m_attackInputBufferTimer = 0.0f;
                m_state = CombatAnimState::Slash01;
                ++m_attackSwingId;
                animator.CrossFadeTo(m_slash01Clip, 0.08f, false, 0.0f);
                ENGINE_LOG_INFO("StateMachine", "Combo 1 triggered -> " + m_slash01Clip);
                startedNewSwing = true;
            }
            else
            {
                const CombatAnimState desired = isMoving ? CombatAnimState::Run : CombatAnimState::Idle;
                if (m_state != desired)
                {
                    m_state = desired;
                    animator.CrossFadeTo(isMoving ? "Player_Run" : "Player_Idle", kCrossFadeDurationSec, true, 0.0f);
                }
            }
            break;

        case CombatAnimState::Slash01:
        {
            const f32 currentFrame = animator.GetCurrentFrame(60.0f);
            if (hasBufferedAttack && currentFrame >= m_comboTransitionFrame)
            {
                m_attackInputBufferTimer = 0.0f;
                m_state = CombatAnimState::Slash02;
                ++m_attackSwingId;
                animator.CrossFadeTo(m_slash02Clip, 0.09f, false, 0.0f);
                ENGINE_LOG_INFO("StateMachine", "Combo 2 chained -> " + m_slash02Clip + "!");
                startedNewSwing = true;
            }
            else if (clipFinishedThisFrame)
            {
                m_state = isMoving ? CombatAnimState::Run : CombatAnimState::Idle;
                animator.CrossFadeTo(isMoving ? "Player_Run" : "Player_Idle", 0.14f, true, 0.0f);
            }
            break;
        }

        case CombatAnimState::Slash02:
            if (clipFinishedThisFrame)
            {
                m_state = isMoving ? CombatAnimState::Run : CombatAnimState::Idle;
                animator.CrossFadeTo(isMoving ? "Player_Run" : "Player_Idle", 0.16f, true, 0.0f);
            }
            break;

        case CombatAnimState::HitReact:
            if (clipFinishedThisFrame)
            {
                m_state = isMoving ? CombatAnimState::Run : CombatAnimState::Idle;
                animator.CrossFadeTo(isMoving ? "Player_Run" : "Player_Idle", 0.12f, true, 0.0f);
            }
            break;
        }

        return startedNewSwing;
    }

    const char* AnimationStateMachine::GetStateName() const noexcept
    {
        switch (m_state)
        {
        case CombatAnimState::Idle:     return "IDLE";
        case CombatAnimState::Run:      return "RUN";
        case CombatAnimState::Slash01:  return "SLASH 01";
        case CombatAnimState::Slash02:  return "SLASH 02 (COMBO!)";
        case CombatAnimState::HitReact: return "HIT REACT";
        default:                        return "UNKNOWN";
        }
    }
} // namespace Engine::Animation
