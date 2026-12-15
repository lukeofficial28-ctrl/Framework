#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "Engine/Scene/World.h"

#include <vector>

namespace Game
{
    enum class DecoyMovePattern : Engine::u8
    {
        Stationary = 0,
        StrafeLeftRight,
        OrbitCircle,
        BackAndForth
    };

    struct DecoyConfig
    {
        Engine::Scene::EntityId EntityId{};
        System::Math::Vector3 AnchorPos{ 0.0f, 0.0f, 3.0f };
        DecoyMovePattern MovePattern = DecoyMovePattern::Stationary;
        bool Immortal = true;
        Engine::f32 LastKnownHP = 1000.0f;
        Engine::f32 TimeSinceHit = 0.0f;
    };

    class TrainingDecoySystem final
    {
    public:
        void Clear() noexcept;
        void RegisterDecoy(
            Engine::Scene::EntityId id,
            const System::Math::Vector3& anchorPos,
            DecoyMovePattern movePattern,
            bool immortal,
            Engine::f32 maxHP);

        void Update(Engine::f32 deltaTimeSec, Engine::Scene::World& world);

        void ResetMetrics() noexcept;
        [[nodiscard]] Engine::f32 GetTotalDamageDealt() const noexcept { return m_totalDamageDealt; }
        [[nodiscard]] Engine::f32 GetLastHitDamage() const noexcept { return m_lastHitDamage; }
        [[nodiscard]] Engine::f32 GetEstimatedDPS() const noexcept;
        [[nodiscard]] bool HasDecoys() const noexcept { return !m_decoys.empty(); }

    private:
        std::vector<DecoyConfig> m_decoys;
        Engine::f32 m_elapsedTime = 0.0f;
        Engine::f32 m_totalDamageDealt = 0.0f;
        Engine::f32 m_lastHitDamage = 0.0f;
        Engine::f32 m_dpsWindowTimer = 0.0f;
    };
} // namespace Game
