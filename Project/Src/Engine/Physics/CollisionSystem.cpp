#include "Engine/Physics/CollisionSystem.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Game
{
    using Engine::f32;
    using Engine::Scene::EntityRecord;
    using Engine::Scene::World;
    namespace
    {
        struct WorldOBB
        {
            System::Math::Vector3 Center{};
            System::Math::Vector3 AxisX{ 1.0f, 0.0f, 0.0f };
            System::Math::Vector3 AxisY{ 0.0f, 1.0f, 0.0f };
            System::Math::Vector3 AxisZ{ 0.0f, 0.0f, 1.0f };
            System::Math::Vector3 HalfExtents{ 0.5f, 0.5f, 0.5f };
        };

        f32 Dot3(const System::Math::Vector3& a, const System::Math::Vector3& b) noexcept
        {
            return a.X * b.X + a.Y * b.Y + a.Z * b.Z;
        }

        WorldOBB BuildWorldOBB(const EntityRecord& entity) noexcept
        {
            const DirectX::XMMATRIX rot =
                DirectX::XMMatrixRotationX(entity.Transform.RotationEuler.X) *
                DirectX::XMMatrixRotationY(entity.Transform.RotationEuler.Y) *
                DirectX::XMMatrixRotationZ(entity.Transform.RotationEuler.Z);

            WorldOBB obb{};
            obb.AxisX = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f), rot)));
            obb.AxisY = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), rot)));
            obb.AxisZ = System::Math::Vector3::FromXMVector(
                DirectX::XMVector3Normalize(DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), rot)));

            const System::Math::Vector3 scaledOffset{
                entity.BoxCollider.CenterOffset.X * entity.Transform.Scale.X,
                entity.BoxCollider.CenterOffset.Y * entity.Transform.Scale.Y,
                entity.BoxCollider.CenterOffset.Z * entity.Transform.Scale.Z
            };
            obb.Center = {
                entity.Transform.Position.X + obb.AxisX.X * scaledOffset.X + obb.AxisY.X * scaledOffset.Y + obb.AxisZ.X * scaledOffset.Z,
                entity.Transform.Position.Y + obb.AxisX.Y * scaledOffset.X + obb.AxisY.Y * scaledOffset.Y + obb.AxisZ.Y * scaledOffset.Z,
                entity.Transform.Position.Z + obb.AxisX.Z * scaledOffset.X + obb.AxisY.Z * scaledOffset.Y + obb.AxisZ.Z * scaledOffset.Z
            };

            obb.HalfExtents = {
                std::max(0.01f, std::abs(entity.Transform.Scale.X) * entity.BoxCollider.HalfExtents.X),
                std::max(0.01f, std::abs(entity.Transform.Scale.Y) * entity.BoxCollider.HalfExtents.Y),
                std::max(0.01f, std::abs(entity.Transform.Scale.Z) * entity.BoxCollider.HalfExtents.Z)
            };
            return obb;
        }

        // Exact Slab Ray-vs-OBB intersection. Returns true with hit distance t in [0, maxDist].
        bool RayIntersectOBB(
            const System::Math::Vector3& rayOrigin,
            const System::Math::Vector3& rayDir,
            f32 maxDist,
            const WorldOBB& obb,
            f32& outHitT) noexcept
        {
            const System::Math::Vector3 delta{
                obb.Center.X - rayOrigin.X,
                obb.Center.Y - rayOrigin.Y,
                obb.Center.Z - rayOrigin.Z
            };

            const System::Math::Vector3 axes[3] = { obb.AxisX, obb.AxisY, obb.AxisZ };
            const f32 extents[3] = { obb.HalfExtents.X, obb.HalfExtents.Y, obb.HalfExtents.Z };

            f32 tMin = 0.0f;
            f32 tMax = maxDist;

            for (int i = 0; i < 3; ++i)
            {
                const f32 e = Dot3(axes[i], delta);
                const f32 f = Dot3(axes[i], rayDir);

                if (std::abs(f) > 1e-6f)
                {
                    f32 t1 = (e - extents[i]) / f;
                    f32 t2 = (e + extents[i]) / f;
                    if (t1 > t2)
                    {
                        std::swap(t1, t2);
                    }
                    tMin = std::max(tMin, t1);
                    tMax = std::min(tMax, t2);
                    if (tMin > tMax)
                    {
                        return false;
                    }
                }
                else
                {
                    if (-e - extents[i] > 0.0f || -e + extents[i] < 0.0f)
                    {
                        return false;
                    }
                }
            }

            if (tMin >= 0.0f && tMin <= maxDist)
            {
                outHitT = tMin;
                return true;
            }
            return false;
        }
    } // namespace

    void PhysicsCollisionSystem::ResolveCapsuleVsStaticColliders(
        const World& world,
        System::Math::Vector3& inOutPosition,
        f32 radius,
        f32 height,
        f32 arenaHalfBound) noexcept
    {
        const f32 capBottomY = inOutPosition.Y;
        const f32 capTopY = inOutPosition.Y + std::max(0.2f, height);

        for (int iter = 0; iter < 3; ++iter)
        {
            for (const auto& entity : world.GetEntities())
            {
                if (!entity.Active || !entity.BoxCollider.Enabled || !entity.BoxCollider.IsStatic)
                {
                    continue;
                }

                const WorldOBB obb = BuildWorldOBB(entity);

                // Vertical overlap check against OBB projected Y bounds
                const f32 obbVertRadius =
                    std::abs(obb.AxisX.Y) * obb.HalfExtents.X +
                    std::abs(obb.AxisY.Y) * obb.HalfExtents.Y +
                    std::abs(obb.AxisZ.Y) * obb.HalfExtents.Z;
                const f32 boxMinY = obb.Center.Y - obbVertRadius;
                const f32 boxMaxY = obb.Center.Y + obbVertRadius;
                if (capTopY <= boxMinY + 0.05f || capBottomY >= boxMaxY - 0.05f)
                {
                    continue;
                }

                // Project capsule center into OBB local XZ space
                const System::Math::Vector3 d{
                    inOutPosition.X - obb.Center.X,
                    0.0f,
                    inOutPosition.Z - obb.Center.Z
                };
                const f32 lx = Dot3(d, obb.AxisX);
                const f32 lz = Dot3(d, obb.AxisZ);

                const f32 clampedX = std::clamp(lx, -obb.HalfExtents.X, obb.HalfExtents.X);
                const f32 clampedZ = std::clamp(lz, -obb.HalfExtents.Z, obb.HalfExtents.Z);

                const f32 diffX = lx - clampedX;
                const f32 diffZ = lz - clampedZ;
                const f32 distSq = diffX * diffX + diffZ * diffZ;

                if (distSq >= radius * radius)
                {
                    continue;
                }

                f32 pushLocalX = 0.0f;
                f32 pushLocalZ = 0.0f;
                if (distSq > 1e-6f)
                {
                    const f32 dist = std::sqrt(distSq);
                    const f32 pen = radius - dist;
                    pushLocalX = (diffX / dist) * pen;
                    pushLocalZ = (diffZ / dist) * pen;
                }
                else
                {
                    // Center is inside box; push out along minimum penetration face
                    const f32 penX = obb.HalfExtents.X - std::abs(lx) + radius;
                    const f32 penZ = obb.HalfExtents.Z - std::abs(lz) + radius;
                    if (penX < penZ)
                    {
                        pushLocalX = (lx >= 0.0f) ? penX : -penX;
                    }
                    else
                    {
                        pushLocalZ = (lz >= 0.0f) ? penZ : -penZ;
                    }
                }

                inOutPosition.X += obb.AxisX.X * pushLocalX + obb.AxisZ.X * pushLocalZ;
                inOutPosition.Z += obb.AxisX.Z * pushLocalX + obb.AxisZ.Z * pushLocalZ;
            }
        }

        // Arena safety outer boundary
        if (arenaHalfBound > 0.0f)
        {
            const f32 limit = std::max(1.0f, arenaHalfBound - radius);
            inOutPosition.X = std::clamp(inOutPosition.X, -limit, limit);
            inOutPosition.Z = std::clamp(inOutPosition.Z, -limit, limit);
        }
    }

    System::Math::Vector3 PhysicsCollisionSystem::ClipCameraSpringArm(
        const World& world,
        const System::Math::Vector3& pivotWS,
        const System::Math::Vector3& desiredCamPosWS,
        f32 wallMargin,
        f32 minArmLength,
        Engine::Rendering::MeshLibrary* meshLibrary) noexcept
    {
        const System::Math::Vector3 diff{
            desiredCamPosWS.X - pivotWS.X,
            desiredCamPosWS.Y - pivotWS.Y,
            desiredCamPosWS.Z - pivotWS.Z
        };
        const f32 rayLen = std::sqrt(diff.X * diff.X + diff.Y * diff.Y + diff.Z * diff.Z);
        if (rayLen < 1e-4f)
        {
            return desiredCamPosWS;
        }

        const System::Math::Vector3 rayDir{ diff.X / rayLen, diff.Y / rayLen, diff.Z / rayLen };
        f32 closestT = rayLen;
        bool hitAny = false;

        // 1. Test explicit camera-blocking BoxColliders
        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.BoxCollider.Enabled || !entity.BoxCollider.IsStatic || !entity.BoxCollider.BlockCamera)
            {
                continue;
            }

            const WorldOBB obb = BuildWorldOBB(entity);
            f32 hitT = 0.0f;
            if (RayIntersectOBB(pivotWS, rayDir, closestT, obb, hitT))
            {
                if (hitT < closestT)
                {
                    closestT = hitT;
                    hitAny = true;
                }
            }
        }

        // 2. Test exact 3D static building / stage meshes (prevents ruined skyscrapers from ever blocking camera!)
        if (meshLibrary)
        {
            const DirectX::XMVECTOR originWS = DirectX::XMVectorSet(pivotWS.X, pivotWS.Y, pivotWS.Z, 1.0f);
            for (const auto& entity : world.GetEntities())
            {
                // Only static environment meshes (skip characters, weapons, animated props)
                if (!entity.Active || !entity.MeshRenderer.Enabled || entity.MeshRenderer.MeshAssetPath.empty() ||
                    entity.Combat.Enabled || entity.Animator.Enabled ||
                    entity.MeshRenderer.MeshAssetPath.find("Weapon") != std::string::npos)
                {
                    continue;
                }
                if (!meshLibrary->IsLoaded(entity.MeshRenderer.MeshAssetPath))
                {
                    continue;
                }
                const auto* mesh = meshLibrary->GetOrLoad(entity.MeshRenderer.MeshAssetPath);
                if (!mesh || !mesh->HasCollisionGeometry())
                {
                    continue;
                }

                const DirectX::XMMATRIX worldMat = entity.Transform.WorldMatrix.ToXMMatrix();
                DirectX::XMVECTOR det{};
                const DirectX::XMMATRIX invWorld = DirectX::XMMatrixInverse(&det, worldMat);
                if (std::abs(DirectX::XMVectorGetX(det)) < 1e-8f)
                {
                    continue;
                }

                const DirectX::XMVECTOR endWS = DirectX::XMVectorSet(
                    pivotWS.X + rayDir.X * closestT,
                    pivotWS.Y + rayDir.Y * closestT,
                    pivotWS.Z + rayDir.Z * closestT,
                    1.0f);
                const System::Math::Vector3 originLS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(originWS, invWorld));
                const System::Math::Vector3 endLS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(endWS, invWorld));

                f32 hitFrac = 1.0f;
                if (mesh->RaycastSegmentLocal(originLS, endLS, hitFrac, 0.03f))
                {
                    const f32 hitT = hitFrac * closestT;
                    if (hitT < closestT)
                    {
                        closestT = hitT;
                        hitAny = true;
                    }
                }
            }
        }

        System::Math::Vector3 resolved = desiredCamPosWS;
        if (hitAny)
        {
            const f32 clampedMin = std::min(minArmLength, rayLen);
            const f32 safeDist = std::clamp(closestT - wallMargin, clampedMin, rayLen);
            resolved = {
                pivotWS.X + rayDir.X * safeDist,
                pivotWS.Y + rayDir.Y * safeDist,
                pivotWS.Z + rayDir.Z * safeDist
            };
        }

        // Prevent camera clipping below character's ground level
        resolved.Y = std::max(resolved.Y, pivotWS.Y - 1.05f);
        return resolved;
    }

    bool PhysicsCollisionSystem::SampleGroundHeight(
        const World& world,
        Engine::Rendering::MeshLibrary& meshLibrary,
        const System::Math::Vector3& position,
        f32 stepUpHeight,
        f32 maxDropHeight,
        f32& outGroundY) noexcept
    {
        const f32 rayStartY = position.Y + std::max(0.15f, stepUpHeight);
        const f32 maxDist = std::max(0.25f, stepUpHeight + maxDropHeight);
        bool hitAny = false;
        f32 bestY = -1e9f;

        for (const auto& entity : world.GetEntities())
        {
            if (!entity.Active || !entity.MeshRenderer.Enabled || !entity.MeshRenderer.MeshCollider)
            {
                continue;
            }
            const auto* mesh = meshLibrary.GetOrLoad(entity.MeshRenderer.MeshAssetPath);
            if (!mesh || !mesh->HasCollisionGeometry())
            {
                continue;
            }

            const DirectX::XMMATRIX worldMat = entity.Transform.WorldMatrix.ToXMMatrix();
            DirectX::XMVECTOR det{};
            const DirectX::XMMATRIX invWorld = DirectX::XMMatrixInverse(&det, worldMat);
            if (std::abs(DirectX::XMVectorGetX(det)) < 1e-8f)
            {
                continue;
            }

            const DirectX::XMVECTOR originWS = DirectX::XMVectorSet(position.X, rayStartY, position.Z, 1.0f);
            const DirectX::XMVECTOR endWS = DirectX::XMVectorSet(position.X, rayStartY - maxDist, position.Z, 1.0f);
            const System::Math::Vector3 originLS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(originWS, invWorld));
            const System::Math::Vector3 endLS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(endWS, invWorld));
            const f32 localMaxDist = std::max(0.05f, originLS.Y - endLS.Y);

            f32 localHitDist = 0.0f;
            if (mesh->RaycastDownLocal(originLS, localMaxDist, localHitDist))
            {
                const DirectX::XMVECTOR hitLS = DirectX::XMVectorSet(originLS.X, originLS.Y - localHitDist, originLS.Z, 1.0f);
                const System::Math::Vector3 hitWS = System::Math::Vector3::FromXMVector(DirectX::XMVector3TransformCoord(hitLS, worldMat));
                if (hitWS.Y <= rayStartY + 0.05f && hitWS.Y >= position.Y - maxDropHeight - 0.05f)
                {
                    if (!hitAny || hitWS.Y > bestY)
                    {
                        bestY = hitWS.Y;
                        hitAny = true;
                    }
                }
            }
        }

        if (hitAny)
        {
            outGroundY = bestY;
        }
        return hitAny;
    }
} // namespace Game
