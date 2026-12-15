#include "Application/Scripts/Character/CombatHitGeometry.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game
{
    namespace
    {
        Engine::f32 SegmentSegmentDistanceSq(
            DirectX::FXMVECTOR p1,
            DirectX::FXMVECTOR q1,
            DirectX::FXMVECTOR p2,
            DirectX::FXMVECTOR q2,
            DirectX::XMVECTOR& outMidPoint) noexcept
        {
            const DirectX::XMVECTOR d1 = DirectX::XMVectorSubtract(q1, p1);
            const DirectX::XMVECTOR d2 = DirectX::XMVectorSubtract(q2, p2);
            const DirectX::XMVECTOR r = DirectX::XMVectorSubtract(p1, p2);

            const Engine::f32 a = DirectX::XMVectorGetX(DirectX::XMVector3Dot(d1, d1));
            const Engine::f32 e = DirectX::XMVectorGetX(DirectX::XMVector3Dot(d2, d2));
            const Engine::f32 f = DirectX::XMVectorGetX(DirectX::XMVector3Dot(d2, r));

            Engine::f32 s = 0.0f;
            Engine::f32 t = 0.0f;

            constexpr Engine::f32 kEps = 1e-6f;
            if (a <= kEps && e <= kEps)
            {
                s = t = 0.0f;
            }
            else if (a <= kEps)
            {
                s = 0.0f;
                t = std::clamp(f / e, 0.0f, 1.0f);
            }
            else
            {
                const Engine::f32 c = DirectX::XMVectorGetX(DirectX::XMVector3Dot(d1, r));
                if (e <= kEps)
                {
                    t = 0.0f;
                    s = std::clamp(-c / a, 0.0f, 1.0f);
                }
                else
                {
                    const Engine::f32 b = DirectX::XMVectorGetX(DirectX::XMVector3Dot(d1, d2));
                    const Engine::f32 denom = a * e - b * b;
                    s = (denom != 0.0f) ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;

                    t = (b * s + f) / e;
                    if (t < 0.0f)
                    {
                        t = 0.0f;
                        s = std::clamp(-c / a, 0.0f, 1.0f);
                    }
                    else if (t > 1.0f)
                    {
                        t = 1.0f;
                        s = std::clamp((b - c) / a, 0.0f, 1.0f);
                    }
                }
            }

            const DirectX::XMVECTOR c1 = DirectX::XMVectorAdd(p1, DirectX::XMVectorScale(d1, s));
            const DirectX::XMVECTOR c2 = DirectX::XMVectorAdd(p2, DirectX::XMVectorScale(d2, t));
            outMidPoint = DirectX::XMVectorScale(DirectX::XMVectorAdd(c1, c2), 0.5f);
            const DirectX::XMVECTOR diff = DirectX::XMVectorSubtract(c1, c2);
            return DirectX::XMVectorGetX(DirectX::XMVector3Dot(diff, diff));
        }
    } // namespace

    bool CombatHitGeometry::CheckHitBoxVsSphere(
        const Engine::Animation::ActiveHitBoxVolume& hitBox,
        const System::Math::Vector3& spherePos,
        Engine::f32 sphereRadius,
        System::Math::Vector3& outContactPoint) noexcept
    {
        const Engine::f32 dx = spherePos.X - hitBox.WorldCenter.X;
        const Engine::f32 dy = spherePos.Y - hitBox.WorldCenter.Y;
        const Engine::f32 dz = spherePos.Z - hitBox.WorldCenter.Z;
        if (hitBox.Shape == Engine::Animation::HitBoxShape::Fan)
        {
            const Engine::f32 fanHalfH = std::max(0.25f, hitBox.FanHeight * 0.5f) + sphereRadius;
            if (std::abs(dy) > fanHalfH)
            {
                return false;
            }
            const Engine::f32 distSq = dx * dx + dz * dz;
            const Engine::f32 maxR = hitBox.Radius + sphereRadius;
            if (distSq > maxR * maxR)
            {
                return false;
            }
            if (distSq > 1e-4f)
            {
                const Engine::f32 dist = std::sqrt(distSq);
                if (dist > sphereRadius * 1.15f)
                {
                    const Engine::f32 invD = 1.0f / dist;
                    const DirectX::XMVECTOR fwdV = DirectX::XMVector3Normalize(
                        DirectX::XMVector3TransformNormal(
                            DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
                            hitBox.BoneWorldMatrix.ToXMMatrix()));
                    const System::Math::Vector3 fwd = System::Math::Vector3::FromXMVector(fwdV);
                    const Engine::f32 fLen = std::sqrt(fwd.X * fwd.X + fwd.Z * fwd.Z);
                    if (fLen > 1e-4f)
                    {
                        const Engine::f32 dot = (dx * invD) * (fwd.X / fLen) + (dz * invD) * (fwd.Z / fLen);
                        const Engine::f32 halfAngleRad = DirectX::XMConvertToRadians(std::clamp(hitBox.FanAngleDegrees, 10.0f, 360.0f) * 0.5f);
                        const Engine::f32 angularMargin = std::atan2(sphereRadius, dist);
                        const Engine::f32 effectiveHalf = std::min(std::numbers::pi_v<Engine::f32>, halfAngleRad + angularMargin);
                        if (dot < std::cos(effectiveHalf))
                        {
                            return false;
                        }
                    }
                }
            }
            outContactPoint = {
                0.5f * (hitBox.WorldCenter.X + spherePos.X),
                0.5f * (hitBox.WorldCenter.Y + spherePos.Y),
                0.5f * (hitBox.WorldCenter.Z + spherePos.Z)
            };
            return true;
        }
        const Engine::f32 hbRad = (hitBox.Shape == Engine::Animation::HitBoxShape::Box)
            ? std::max({ hitBox.BoxHalfExtents.X, hitBox.BoxHalfExtents.Y, hitBox.BoxHalfExtents.Z })
            : (hitBox.Radius + hitBox.CapsuleHalfHeight);
        const Engine::f32 combined = hbRad + sphereRadius;
        if ((dx * dx + dy * dy + dz * dz) <= combined * combined)
        {
            outContactPoint = {
                0.5f * (hitBox.WorldCenter.X + spherePos.X),
                0.5f * (hitBox.WorldCenter.Y + spherePos.Y),
                0.5f * (hitBox.WorldCenter.Z + spherePos.Z)
            };
            return true;
        }
        return false;
    }

    bool CombatHitGeometry::CheckHitBoxVsHurtBox(
        const Engine::Animation::ActiveHitBoxVolume& hitBox,
        const Engine::Scene::EntityRecord& target,
        Engine::f32 obbHurtBoxPadding,
        System::Math::Vector3& outContactPoint) noexcept
    {
        const Engine::f32 hurtR = target.Combat.HurtBoxRadius;
        const Engine::f32 hurtH = std::max(target.Combat.HurtBoxHeight, hurtR * 2.0f);
        const System::Math::Vector3 targetCenter{
            target.Transform.Position.X,
            target.Transform.Position.Y + hurtH * 0.5f,
            target.Transform.Position.Z
        };

        if (hitBox.Shape == Engine::Animation::HitBoxShape::Fan)
        {
            const Engine::f32 fanHalfH = std::max(0.25f, hitBox.FanHeight * 0.5f);
            if (target.Transform.Position.Y + hurtH < hitBox.WorldCenter.Y - fanHalfH ||
                target.Transform.Position.Y > hitBox.WorldCenter.Y + fanHalfH)
            {
                return false;
            }

            const Engine::f32 dx = targetCenter.X - hitBox.WorldCenter.X;
            const Engine::f32 dz = targetCenter.Z - hitBox.WorldCenter.Z;
            const Engine::f32 distSq = dx * dx + dz * dz;
            const Engine::f32 maxR = hitBox.Radius + hurtR;
            if (distSq > maxR * maxR)
            {
                return false;
            }

            if (distSq > 1e-4f)
            {
                const Engine::f32 dist = std::sqrt(distSq);
                if (dist > hurtR * 1.15f)
                {
                    const Engine::f32 invD = 1.0f / dist;
                    const DirectX::XMVECTOR fwdV = DirectX::XMVector3Normalize(
                        DirectX::XMVector3TransformNormal(
                            DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
                            hitBox.BoneWorldMatrix.ToXMMatrix()));
                    const System::Math::Vector3 fwd = System::Math::Vector3::FromXMVector(fwdV);
                    const Engine::f32 fLen = std::sqrt(fwd.X * fwd.X + fwd.Z * fwd.Z);
                    if (fLen > 1e-4f)
                    {
                        const Engine::f32 dot = (dx * invD) * (fwd.X / fLen) + (dz * invD) * (fwd.Z / fLen);
                        const Engine::f32 halfAngleRad = DirectX::XMConvertToRadians(std::clamp(hitBox.FanAngleDegrees, 10.0f, 360.0f) * 0.5f);
                        const Engine::f32 angularMargin = std::atan2(hurtR, dist);
                        const Engine::f32 effectiveHalf = std::min(std::numbers::pi_v<Engine::f32>, halfAngleRad + angularMargin);
                        if (dot < std::cos(effectiveHalf))
                        {
                            return false;
                        }
                    }
                }
            }
            if (distSq > 1e-4f)
            {
                const Engine::f32 invD = 1.0f / std::sqrt(distSq);
                const Engine::f32 surfaceOff = std::min(hurtR * 0.72f, std::sqrt(distSq) * 0.45f);
                outContactPoint = {
                    targetCenter.X - dx * invD * surfaceOff,
                    std::clamp(hitBox.WorldCenter.Y, target.Transform.Position.Y + 0.35f, target.Transform.Position.Y + hurtH - 0.15f),
                    targetCenter.Z - dz * invD * surfaceOff
                };
            }
            else
            {
                outContactPoint = targetCenter;
            }
            return true;
        }

        if (hitBox.Shape == Engine::Animation::HitBoxShape::Box)
        {
            const DirectX::XMMATRIX basis = hitBox.BoneWorldMatrix.ToXMMatrix();
            const System::Math::Vector3 ax = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), basis)));
            const System::Math::Vector3 ay = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), basis)));
            const System::Math::Vector3 az = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), basis)));

            const System::Math::Vector3 d{
                targetCenter.X - hitBox.WorldCenter.X,
                targetCenter.Y - hitBox.WorldCenter.Y,
                targetCenter.Z - hitBox.WorldCenter.Z
            };
            const Engine::f32 lx = d.X * ax.X + d.Y * ax.Y + d.Z * ax.Z;
            const Engine::f32 ly = d.X * ay.X + d.Y * ay.Y + d.Z * ay.Z;
            const Engine::f32 lz = d.X * az.X + d.Y * az.Y + d.Z * az.Z;

            const Engine::f32 cx = std::clamp(lx, -hitBox.BoxHalfExtents.X, hitBox.BoxHalfExtents.X);
            const Engine::f32 cy = std::clamp(ly, -hitBox.BoxHalfExtents.Y, hitBox.BoxHalfExtents.Y);
            const Engine::f32 cz = std::clamp(lz, -hitBox.BoxHalfExtents.Z, hitBox.BoxHalfExtents.Z);

            const Engine::f32 ex = lx - cx;
            const Engine::f32 ey = ly - cy;
            const Engine::f32 ez = lz - cz;
            const Engine::f32 effectiveR = hurtR + obbHurtBoxPadding;
            if (ex * ex + ey * ey + ez * ez <= effectiveR * effectiveR)
            {
                outContactPoint = {
                    hitBox.WorldCenter.X + ax.X * cx + ay.X * cy + az.X * cz,
                    hitBox.WorldCenter.Y + ax.Y * cx + ay.Y * cy + az.Y * cz,
                    hitBox.WorldCenter.Z + ax.Z * cx + ay.Z * cy + az.Z * cz
                };
                return true;
            }
            return false;
        }

        // Sphere or Capsule along bone local Z axis
        const DirectX::XMVECTOR hitCenter = hitBox.WorldCenter.ToXMVector();
        DirectX::XMVECTOR hitP1 = hitCenter;
        DirectX::XMVECTOR hitP2 = hitCenter;
        if (hitBox.Shape == Engine::Animation::HitBoxShape::Capsule && hitBox.CapsuleHalfHeight > 1e-4f)
        {
            const DirectX::XMVECTOR axisZ = DirectX::XMVector3Normalize(
                DirectX::XMVector3TransformNormal(
                    DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f),
                    hitBox.BoneWorldMatrix.ToXMMatrix()));
            hitP1 = DirectX::XMVectorSubtract(hitCenter, DirectX::XMVectorScale(axisZ, hitBox.CapsuleHalfHeight));
            hitP2 = DirectX::XMVectorAdd(hitCenter, DirectX::XMVectorScale(axisZ, hitBox.CapsuleHalfHeight));
        }

        const DirectX::XMVECTOR hurtBottom = DirectX::XMVectorSet(
            target.Transform.Position.X,
            target.Transform.Position.Y + hurtR,
            target.Transform.Position.Z,
            1.0f);
        const DirectX::XMVECTOR hurtTop = DirectX::XMVectorSet(
            target.Transform.Position.X,
            target.Transform.Position.Y + hurtH - hurtR,
            target.Transform.Position.Z,
            1.0f);

        DirectX::XMVECTOR midPoint{};
        const Engine::f32 distSq = SegmentSegmentDistanceSq(hitP1, hitP2, hurtBottom, hurtTop, midPoint);
        const Engine::f32 combinedRadius = hitBox.Radius + hurtR;
        if (distSq <= combinedRadius * combinedRadius)
        {
            outContactPoint = System::Math::Vector3::FromXMVector(midPoint);
            return true;
        }
        return false;
    }
} // namespace Game
