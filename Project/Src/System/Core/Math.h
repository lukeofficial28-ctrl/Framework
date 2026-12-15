#pragma once

#include "System/Core/CoreTypes.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace System::Math
{
    inline constexpr f32 kPi = 3.14159265358979323846f;
    inline constexpr f32 kTwoPi = kPi * 2.0f;
    inline constexpr f32 kDegToRad = kPi / 180.0f;
    inline constexpr f32 kRadToDeg = 180.0f / kPi;

    struct Vector2
    {
        f32 X = 0.0f;
        f32 Y = 0.0f;
    };

    struct Vector3
    {
        f32 X = 0.0f;
        f32 Y = 0.0f;
        f32 Z = 0.0f;

        [[nodiscard]] DirectX::XMVECTOR ToXMVector() const noexcept
        {
            return DirectX::XMVectorSet(X, Y, Z, 0.0f);
        }

        [[nodiscard]] static Vector3 FromXMVector(DirectX::FXMVECTOR v) noexcept
        {
            DirectX::XMFLOAT3 f{};
            DirectX::XMStoreFloat3(&f, v);
            return { f.x, f.y, f.z };
        }

        [[nodiscard]] f32 LengthSquared() const noexcept
        {
            return X * X + Y * Y + Z * Z;
        }

        [[nodiscard]] f32 Length() const noexcept
        {
            return std::sqrt(LengthSquared());
        }

        [[nodiscard]] Vector3 Normalized() const noexcept
        {
            const f32 len = Length();
            if (len <= 1e-6f)
            {
                return { 0.0f, 0.0f, 0.0f };
            }
            const f32 inv = 1.0f / len;
            return { X * inv, Y * inv, Z * inv };
        }

        [[nodiscard]] Vector3 operator+(const Vector3& rhs) const noexcept { return { X + rhs.X, Y + rhs.Y, Z + rhs.Z }; }
        [[nodiscard]] Vector3 operator-(const Vector3& rhs) const noexcept { return { X - rhs.X, Y - rhs.Y, Z - rhs.Z }; }
        [[nodiscard]] Vector3 operator*(f32 s) const noexcept { return { X * s, Y * s, Z * s }; }
        Vector3& operator+=(const Vector3& rhs) noexcept { X += rhs.X; Y += rhs.Y; Z += rhs.Z; return *this; }
        Vector3& operator-=(const Vector3& rhs) noexcept { X -= rhs.X; Y -= rhs.Y; Z -= rhs.Z; return *this; }
    };

    struct Vector4
    {
        f32 X = 0.0f;
        f32 Y = 0.0f;
        f32 Z = 0.0f;
        f32 W = 0.0f;
    };

    struct Quaternion
    {
        f32 X = 0.0f;
        f32 Y = 0.0f;
        f32 Z = 0.0f;
        f32 W = 1.0f;

        [[nodiscard]] DirectX::XMVECTOR ToXMVector() const noexcept
        {
            return DirectX::XMVectorSet(X, Y, Z, W);
        }
    };

    struct Matrix4x4
    {
        DirectX::XMFLOAT4X4 M = []()
        {
            DirectX::XMFLOAT4X4 identity{};
            DirectX::XMStoreFloat4x4(&identity, DirectX::XMMatrixIdentity());
            return identity;
        }();

        [[nodiscard]] DirectX::XMMATRIX ToXMMatrix() const noexcept
        {
            return DirectX::XMLoadFloat4x4(&M);
        }

        [[nodiscard]] static Matrix4x4 FromXMMatrix(DirectX::FXMMATRIX mat) noexcept
        {
            Matrix4x4 result{};
            DirectX::XMStoreFloat4x4(&result.M, mat);
            return result;
        }

        [[nodiscard]] static Matrix4x4 Identity() noexcept
        {
            return FromXMMatrix(DirectX::XMMatrixIdentity());
        }

        [[nodiscard]] static Matrix4x4 CreateTRS(const Vector3& translation, const Vector3& eulerRadians, const Vector3& scale) noexcept
        {
            const DirectX::XMMATRIX s = DirectX::XMMatrixScaling(scale.X, scale.Y, scale.Z);
            const DirectX::XMMATRIX r =
                DirectX::XMMatrixRotationX(eulerRadians.X) *
                DirectX::XMMatrixRotationY(eulerRadians.Y) *
                DirectX::XMMatrixRotationZ(eulerRadians.Z);
            const DirectX::XMMATRIX t = DirectX::XMMatrixTranslation(translation.X, translation.Y, translation.Z);
            return FromXMMatrix(s * r * t);
        }
    };

    [[nodiscard]] inline f32 Lerp(f32 a, f32 b, f32 t) noexcept
    {
        return a + (b - a) * t;
    }

    [[nodiscard]] inline Vector3 Lerp(const Vector3& a, const Vector3& b, f32 t) noexcept
    {
        return { Lerp(a.X, b.X, t), Lerp(a.Y, b.Y, t), Lerp(a.Z, b.Z, t) };
    }

    [[nodiscard]] inline f32 Dot(const Vector3& a, const Vector3& b) noexcept
    {
        return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
    }

    [[nodiscard]] inline f32 WrapAngleRad(f32 angle) noexcept
    {
        while (angle > kPi) angle -= kTwoPi;
        while (angle < -kPi) angle += kTwoPi;
        return angle;
    }
} // namespace System::Math

namespace Math = System::Math;

