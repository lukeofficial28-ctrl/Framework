#pragma once

#include "System/Core/Math.h"

#include <DirectXMath.h>
#include <string>

namespace Engine::Scene
{
    struct TransformComponent
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 RotationEuler{ 0.0f, 0.0f, 0.0f }; // Radians (Pitch X, Yaw Y, Roll Z)
        System::Math::Vector3 Scale{ 1.0f, 1.0f, 1.0f };
        System::Math::Matrix4x4 WorldMatrix = System::Math::Matrix4x4::Identity();
        bool Dirty = true;
        bool UseDirectWorldMatrix = false;
        std::string AttachParentName;
        std::string AttachBoneName;

        [[nodiscard]] System::Math::Vector3 GetForward() const noexcept
        {
            const DirectX::XMMATRIX rot =
                DirectX::XMMatrixRotationX(RotationEuler.X) *
                DirectX::XMMatrixRotationY(RotationEuler.Y) *
                DirectX::XMMatrixRotationZ(RotationEuler.Z);
            const DirectX::XMVECTOR fwd = DirectX::XMVector3Normalize(
                DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rot));
            return System::Math::Vector3::FromXMVector(fwd);
        }
    };
} // namespace Engine::Scene
