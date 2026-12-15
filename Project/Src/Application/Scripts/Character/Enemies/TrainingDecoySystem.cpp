#include "Application/Scripts/Character/Enemies/TrainingDecoySystem.h"

#include <algorithm>
#include <cmath>

namespace Game
{
    namespace
    {
        constexpr Engine::f32 kMinDpsWindowSec = 0.1f;
        constexpr Engine::f32 kImmortalResetHpThreshold = 1.0f;
        constexpr Engine::f32 kImmortalAutoHealDelaySec = 2.0f;
        constexpr Engine::f32 kStrafeFreqRadPerSec = 1.6f;
        constexpr Engine::f32 kStrafeAmplitudeM = 2.8f;
        constexpr Engine::f32 kOrbitFreqRadPerSec = 1.2f;
        constexpr Engine::f32 kOrbitRadiusM = 2.6f;
        constexpr Engine::f32 kBackForthFreqRadPerSec = 1.5f;
        constexpr Engine::f32 kBackForthAmplitudeM = 2.4f;
        constexpr Engine::f32 kPositionFollowRate = 6.0f;
    } // namespace

    void TrainingDecoySystem::Clear() noexcept
    {
        m_decoys.clear();
        m_elapsedTime = 0.0f;
        ResetMetrics();
    }

    void TrainingDecoySystem::ResetMetrics() noexcept
    {
        m_totalDamageDealt = 0.0f;
        m_lastHitDamage = 0.0f;
        m_dpsWindowTimer = 0.0f;
    }

    void TrainingDecoySystem::RegisterDecoy(
        Engine::Scene::EntityId id,
        const System::Math::Vector3& anchorPos,
        DecoyMovePattern movePattern,
        bool immortal,
        Engine::f32 maxHP)
    {
        DecoyConfig cfg{};
        cfg.EntityId = id;
        cfg.AnchorPos = anchorPos;
        cfg.MovePattern = movePattern;
        cfg.Immortal = immortal;
        cfg.LastKnownHP = maxHP;
        m_decoys.push_back(cfg);
    }

    Engine::f32 TrainingDecoySystem::GetEstimatedDPS() const noexcept
    {
        if (m_dpsWindowTimer < kMinDpsWindowSec)
        {
            return 0.0f;
        }
        return m_totalDamageDealt / m_dpsWindowTimer;
    }

    void TrainingDecoySystem::Update(Engine::f32 deltaTimeSec, Engine::Scene::World& world)
    {
        if (m_decoys.empty() || deltaTimeSec <= 0.0f)
        {
            return;
        }

        m_elapsedTime += deltaTimeSec;
        if (m_totalDamageDealt > 0.0f)
        {
            m_dpsWindowTimer += deltaTimeSec;
        }

        for (auto& decoy : m_decoys)
        {
            auto* ent = world.FindEntity(decoy.EntityId);
            if (!ent || !ent->Active)
            {
                continue;
            }

            // Track damage dealt & maintain immortality for infinite practice
            if (ent->Combat.Enabled)
            {
                if (ent->Combat.CurrentHP < decoy.LastKnownHP)
                {
                    const Engine::f32 dmg = decoy.LastKnownHP - ent->Combat.CurrentHP;
                    m_lastHitDamage = dmg;
                    m_totalDamageDealt += dmg;
                    decoy.TimeSinceHit = 0.0f;
                }
                else
                {
                    decoy.TimeSinceHit += deltaTimeSec;
                }

                if (decoy.Immortal)
                {
                    if (ent->Combat.IsDead || ent->Combat.CurrentHP <= kImmortalResetHpThreshold)
                    {
                        ent->Combat.IsDead = false;
                        ent->Combat.CurrentHP = ent->Combat.MaxHP;
                        ent->Transform.RotationEuler.X = 0.0f;
                        ent->Transform.Dirty = true;
                    }
                    else if (decoy.TimeSinceHit >= kImmortalAutoHealDelaySec && ent->Combat.CurrentHP < ent->Combat.MaxHP)
                    {
                        ent->Combat.CurrentHP = ent->Combat.MaxHP;
                    }
                }
                decoy.LastKnownHP = ent->Combat.CurrentHP;
            }

            // Move patterns for testing hit tracking & spacing
            if (!ent->Combat.IsDead && decoy.MovePattern != DecoyMovePattern::Stationary)
            {
                System::Math::Vector3 targetPos = decoy.AnchorPos;
                switch (decoy.MovePattern)
                {
                case DecoyMovePattern::StrafeLeftRight:
                    targetPos.X += std::sin(m_elapsedTime * kStrafeFreqRadPerSec) * kStrafeAmplitudeM;
                    break;
                case DecoyMovePattern::OrbitCircle:
                    targetPos.X += std::sin(m_elapsedTime * kOrbitFreqRadPerSec) * kOrbitRadiusM;
                    targetPos.Z += (std::cos(m_elapsedTime * kOrbitFreqRadPerSec) - 1.0f) * kOrbitRadiusM;
                    break;
                case DecoyMovePattern::BackAndForth:
                    targetPos.Z += std::sin(m_elapsedTime * kBackForthFreqRadPerSec) * kBackForthAmplitudeM;
                    break;
                default:
                    break;
                }

                const Engine::f32 blend = std::min(1.0f, deltaTimeSec * kPositionFollowRate);
                ent->Transform.Position.X += (targetPos.X - ent->Transform.Position.X) * blend;
                ent->Transform.Position.Z += (targetPos.Z - ent->Transform.Position.Z) * blend;
                ent->Transform.Dirty = true;
            }
        }
    }
} // namespace Game
