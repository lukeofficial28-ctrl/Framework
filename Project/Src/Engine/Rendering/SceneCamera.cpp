#include "Engine/Rendering/SceneCamera.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>

namespace Engine::Rendering
{
    namespace
    {
        constexpr f32 kMaxPitchRadians = 1.53589f; // ~88 degrees
    } // namespace

    void SceneCamera::UpdateFreeCamera(
        const System::Platform::InputDevice& input,
        f32 deltaTimeSec,
        bool allowMouseLook,
        bool allowKeyboardMove,
        bool allowWheelSpeed)
    {
        if (allowWheelSpeed)
        {
            const f32 wheel = input.GetWheelDelta();
            if (std::abs(wheel) > 0.001f)
            {
                MoveSpeed = std::clamp(MoveSpeed * std::pow(1.18f, wheel), 0.5f, 100.0f);
            }
        }

        const bool rmbDown = input.IsMouseDown(System::Platform::MouseButton::Right);
        if (allowMouseLook && rmbDown)
        {
            YawRadians += input.GetMouseDeltaX() * MouseSensitivity;
            PitchRadians -= input.GetMouseDeltaY() * MouseSensitivity;
            PitchRadians = std::clamp(PitchRadians, -kMaxPitchRadians, kMaxPitchRadians);
        }

        if (allowKeyboardMove)
        {
            const System::Math::Vector3 forward = GetForward();
            const System::Math::Vector3 right = GetRight();

            f32 forwardInput = 0.0f;
            f32 rightInput = 0.0f;
            f32 upInput = 0.0f;

            if (input.IsKeyDown('W')) forwardInput += 1.0f;
            if (input.IsKeyDown('S')) forwardInput -= 1.0f;
            if (input.IsKeyDown('D')) rightInput += 1.0f;
            if (input.IsKeyDown('A')) rightInput -= 1.0f;
            if (input.IsKeyDown('E')) upInput += 1.0f;
            if (input.IsKeyDown('Q')) upInput -= 1.0f;

            if (forwardInput != 0.0f || rightInput != 0.0f || upInput != 0.0f)
            {
                const f32 speedMultiplier = input.IsKeyDown(VK_SHIFT) ? 2.5f : 1.0f;
                const f32 step = MoveSpeed * speedMultiplier * deltaTimeSec;

                DirectX::XMVECTOR move = DirectX::XMVectorZero();
                move = DirectX::XMVectorAdd(move, DirectX::XMVectorScale(forward.ToXMVector(), forwardInput));
                move = DirectX::XMVectorAdd(move, DirectX::XMVectorScale(right.ToXMVector(), rightInput));
                move = DirectX::XMVectorAdd(move, DirectX::XMVectorSet(0.0f, upInput, 0.0f, 0.0f));

                const f32 lenSq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(move));
                if (lenSq > 1e-6f)
                {
                    move = DirectX::XMVector3Normalize(move);
                    const DirectX::XMVECTOR newPos = DirectX::XMVectorAdd(
                        Position.ToXMVector(), DirectX::XMVectorScale(move, step));
                    Position = System::Math::Vector3::FromXMVector(newPos);
                }
            }
        }
    }

    void SceneCamera::LookAt(const System::Math::Vector3& position, const System::Math::Vector3& target)
    {
        Position = position;
        const f32 dx = target.X - position.X;
        const f32 dy = target.Y - position.Y;
        const f32 dz = target.Z - position.Z;
        const f32 horizontalLen = std::sqrt(dx * dx + dz * dz);

        YawRadians = std::atan2(dx, dz);
        PitchRadians = std::clamp(std::atan2(dy, std::max(horizontalLen, 1e-5f)), -kMaxPitchRadians, kMaxPitchRadians);
    }

    System::Math::Vector3 SceneCamera::GetForward() const noexcept
    {
        const f32 cosPitch = std::cos(PitchRadians);
        return {
            cosPitch * std::sin(YawRadians),
            std::sin(PitchRadians),
            cosPitch * std::cos(YawRadians)
        };
    }

    System::Math::Vector3 SceneCamera::GetRight() const noexcept
    {
        const DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        const DirectX::XMVECTOR forward = GetForward().ToXMVector();
        const DirectX::XMVECTOR right = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(up, forward));
        return System::Math::Vector3::FromXMVector(right);
    }

    System::Math::Vector3 SceneCamera::GetUp() const noexcept
    {
        const DirectX::XMVECTOR forward = GetForward().ToXMVector();
        const DirectX::XMVECTOR right = GetRight().ToXMVector();
        const DirectX::XMVECTOR up = DirectX::XMVector3Normalize(DirectX::XMVector3Cross(forward, right));
        return System::Math::Vector3::FromXMVector(up);
    }

    void SceneCamera::AddShake(f32 intensity, f32 durationSec) noexcept
    {
        const f32 safeDur = std::max(durationSec, 0.01f);
        if (intensity >= m_shakeIntensity || m_shakeRemaining <= 0.0f)
        {
            m_shakeIntensity = intensity;
        }
        m_shakeRemaining = std::max(m_shakeRemaining, safeDur);
        m_shakeDuration = std::max(m_shakeDuration, m_shakeRemaining);
    }

    void SceneCamera::AddRollKick(f32 deltaDegrees, f32 durationSec) noexcept
    {
        const f32 rad = DirectX::XMConvertToRadians(std::clamp(deltaDegrees, -8.0f, 8.0f));
        const f32 safeDur = std::max(durationSec, 0.06f);
        if (std::abs(rad) >= std::abs(m_rollPeakRad) || m_rollRemaining <= 0.0f)
        {
            m_rollPeakRad = rad;
        }
        m_rollDuration = safeDur;
        m_rollRemaining = safeDur;
    }

    void SceneCamera::UpdateShake(f32 deltaTimeSec) noexcept
    {
        if (m_rollRemaining > 0.0f && m_rollDuration > 0.0f)
        {
            m_rollRemaining = std::max(0.0f, m_rollRemaining - deltaTimeSec);
            const f32 elapsed = 1.0f - std::clamp(m_rollRemaining / m_rollDuration, 0.0f, 1.0f);
            // Fast punch-in (first 22%), smooth spring-out back to horizon
            const f32 env = (elapsed < 0.22f)
                ? (elapsed / 0.22f)
                : std::pow(1.0f - (elapsed - 0.22f) / 0.78f, 1.8f);
            m_rollAngleRad = m_rollPeakRad * env;
            if (m_rollRemaining <= 0.0f)
            {
                m_rollAngleRad = 0.0f;
                m_rollPeakRad = 0.0f;
                m_rollDuration = 0.0f;
            }
        }
        else
        {
            m_rollAngleRad = 0.0f;
        }

        if (m_shakeRemaining <= 0.0f)
        {
            m_shakeOffset = { 0.0f, 0.0f, 0.0f };
            m_shakeIntensity = 0.0f;
            m_shakeDuration = 0.0f;
            return;
        }

        m_shakeRemaining = std::max(0.0f, m_shakeRemaining - deltaTimeSec);
        m_shakePhase += deltaTimeSec * 72.0f;

        const f32 decay = (m_shakeDuration > 0.0f) ? std::clamp(m_shakeRemaining / m_shakeDuration, 0.0f, 1.0f) : 0.0f;
        const f32 amp = m_shakeIntensity * decay;

        const System::Math::Vector3 right = GetRight();
        const System::Math::Vector3 up = GetUp();
        const f32 sx = std::sin(m_shakePhase * 1.13f) * amp;
        const f32 sy = std::cos(m_shakePhase * 1.67f) * amp;

        m_shakeOffset = {
            right.X * sx + up.X * sy,
            right.Y * sx + up.Y * sy,
            right.Z * sx + up.Z * sy
        };
    }

    System::Math::Matrix4x4 SceneCamera::GetViewMatrix() const noexcept
    {
        const DirectX::XMVECTOR eye = DirectX::XMVectorSet(
            Position.X + m_shakeOffset.X,
            Position.Y + m_shakeOffset.Y,
            Position.Z + m_shakeOffset.Z,
            1.0f);
        const DirectX::XMVECTOR dir = GetForward().ToXMVector();
        DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
        if (std::abs(m_rollAngleRad) > 1e-4f)
        {
            const DirectX::XMVECTOR right = GetRight().ToXMVector();
            const f32 cr = std::cos(m_rollAngleRad);
            const f32 sr = std::sin(m_rollAngleRad);
            up = DirectX::XMVector3Normalize(
                DirectX::XMVectorAdd(
                    DirectX::XMVectorScale(up, cr),
                    DirectX::XMVectorScale(right, sr)));
        }
        return System::Math::Matrix4x4::FromXMMatrix(DirectX::XMMatrixLookToLH(eye, dir, up));
    }

    System::Math::Matrix4x4 SceneCamera::GetProjectionMatrix(f32 aspectRatio) const noexcept
    {
        const f32 effAspect = (AspectOverride > 0.05f) ? AspectOverride : aspectRatio;
        const f32 safeAspect = std::max(effAspect, 0.01f);
        const f32 fovRad = DirectX::XMConvertToRadians(std::clamp(FOVDegrees, 15.0f, 120.0f));
        return System::Math::Matrix4x4::FromXMMatrix(
            DirectX::XMMatrixPerspectiveFovLH(fovRad, safeAspect, NearZ, FarZ));
    }

    System::Math::Matrix4x4 SceneCamera::GetViewProjectionMatrix(f32 aspectRatio) const noexcept
    {
        const DirectX::XMMATRIX view = GetViewMatrix().ToXMMatrix();
        const DirectX::XMMATRIX proj = GetProjectionMatrix(aspectRatio).ToXMMatrix();
        return System::Math::Matrix4x4::FromXMMatrix(view * proj);
    }
} // namespace Engine::Rendering
