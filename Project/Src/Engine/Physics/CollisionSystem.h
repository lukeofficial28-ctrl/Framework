#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Scene/World.h"

namespace Game
{
    class PhysicsCollisionSystem final
    {
    public:
        // Pushes a character capsule (XZ circle + vertical span [pos.Y, pos.Y + height]) out of all static BoxColliders.
        static void ResolveCapsuleVsStaticColliders(
            const Engine::Scene::World& world,
            System::Math::Vector3& inOutPosition,
            Engine::f32 radius,
            Engine::f32 height,
            Engine::f32 arenaHalfBound = 0.0f) noexcept;

        // Samples exact ground/ramp elevation Y under a world position by raycasting all static MeshCollider meshes.
        // Returns true if a ground surface was found within [pos.Y - maxDropHeight, pos.Y + stepUpHeight].
        [[nodiscard]] static bool SampleGroundHeight(
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary& meshLibrary,
            const System::Math::Vector3& position,
            Engine::f32 stepUpHeight,
            Engine::f32 maxDropHeight,
            Engine::f32& outGroundY) noexcept;

        // Clips a TPS / Orbit SpringArm camera ray from pivotWS to desiredCamPosWS against static
        // camera-blocking BoxColliders AND (when meshLibrary is provided) static 3D building/stage geometry.
        [[nodiscard]] static System::Math::Vector3 ClipCameraSpringArm(
            const Engine::Scene::World& world,
            const System::Math::Vector3& pivotWS,
            const System::Math::Vector3& desiredCamPosWS,
            Engine::f32 wallMargin = 0.45f,
            Engine::f32 minArmLength = 0.85f,
            Engine::Rendering::MeshLibrary* meshLibrary = nullptr) noexcept;
    };
} // namespace Game
