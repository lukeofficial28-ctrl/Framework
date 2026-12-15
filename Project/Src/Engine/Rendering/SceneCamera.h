#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Platform/InputDevice.h"
#include "System/Core/Math.h"

namespace Engine::Rendering
{
    class SceneCamera final
    {
    public:
        SceneCamera() = default;

        void UpdateFreeCamera(
            const System::Platform::InputDevice& input,
            f32 deltaTimeSec,
            bool allowMouseLook,
            bool allowKeyboardMove,
            bool allowWheelSpeed);

        void LookAt(const System::Math::Vector3& position, const System::Math::Vector3& target);
        void LookAt(const System::Math::Vector3& target) { LookAt(Position, target); }

        [[nodiscard]] const System::Math::Vector3& GetPosition() const noexcept { return Position; }
        void SetPosition(const System::Math::Vector3& pos) noexcept { Position = pos; }
        [[nodiscard]] f32 GetYaw() const noexcept { return YawRadians; }
        [[nodiscard]] f32 GetPitch() const noexcept { return PitchRadians; }
        void SetYawPitch(f32 yawRad, f32 pitchRad) noexcept { YawRadians = yawRad; PitchRadians = pitchRad; }

        void AddShake(f32 intensity, f32 durationSec) noexcept;
        void AddRollKick(f32 deltaDegrees, f32 durationSec = 0.18f) noexcept;
        void UpdateShake(f32 deltaTimeSec) noexcept;

        [[nodiscard]] System::Math::Vector3 GetForward() const noexcept;
        [[nodiscard]] System::Math::Vector3 GetRight() const noexcept;
        [[nodiscard]] System::Math::Vector3 GetUp() const noexcept;

        [[nodiscard]] System::Math::Matrix4x4 GetViewMatrix() const noexcept;
        [[nodiscard]] System::Math::Matrix4x4 GetProjectionMatrix(f32 aspectRatio) const noexcept;
        [[nodiscard]] System::Math::Matrix4x4 GetViewProjectionMatrix(f32 aspectRatio) const noexcept;

        System::Math::Vector3 Position{ 0.0f, 3.0f, -7.5f };
        f32 YawRadians = 0.0f;
        f32 PitchRadians = -0.25f;
        f32 FOVDegrees = 60.0f;
        f32 NearZ = 0.1f;
        f32 FarZ = 500.0f;
        f32 MoveSpeed = 8.0f;
        f32 MouseSensitivity = 0.0045f;
        f32 AspectOverride = 0.0f; // > 0 overrides aspect ratio (e.g. docked Editor central viewport)

    private:
        f32 m_shakeIntensity = 0.0f;
        f32 m_shakeDuration = 0.0f;
        f32 m_shakeRemaining = 0.0f;
        f32 m_shakePhase = 0.0f;
        System::Math::Vector3 m_shakeOffset{ 0.0f, 0.0f, 0.0f };
        f32 m_rollAngleRad = 0.0f;
        f32 m_rollPeakRad = 0.0f;
        f32 m_rollRemaining = 0.0f;
        f32 m_rollDuration = 0.0f;
    };
} // namespace Engine::Rendering
