#pragma once

#include "Engine/Animation/AnimationNotifySystem.h"
#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Scene/World.h"

namespace Game
{
    // Pure geometric HitBox vs HurtBox / WeakPoint intersection queries.
    class CombatHitGeometry final
    {
    public:
        [[nodiscard]] static bool CheckHitBoxVsHurtBox(
            const Engine::Animation::ActiveHitBoxVolume& hitBox,
            const Engine::Scene::EntityRecord& target,
            Engine::f32 obbHurtBoxPadding,
            System::Math::Vector3& outContactPoint) noexcept;

        [[nodiscard]] static bool CheckHitBoxVsSphere(
            const Engine::Animation::ActiveHitBoxVolume& hitBox,
            const System::Math::Vector3& spherePos,
            Engine::f32 sphereRadius,
            System::Math::Vector3& outContactPoint) noexcept;
    };
} // namespace Game
