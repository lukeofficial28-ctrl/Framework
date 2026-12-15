#include "Engine/Animation/AnimationNotifySystem.h"
#include "System/Core/Logger.h"

#include <DirectXMath.h>
#include <cstdio>

namespace Engine::Animation
{
    namespace
    {
        System::Math::Vector3 ComputeBoneOffsetWorldPosition(
            const System::Math::Matrix4x4& boneWorldMatrix,
            const System::Math::Vector3& localOffset) noexcept
        {
            const DirectX::XMVECTOR localPos = DirectX::XMVectorSet(localOffset.X, localOffset.Y, localOffset.Z, 1.0f);
            const DirectX::XMVECTOR worldPos = DirectX::XMVector3TransformCoord(localPos, boneWorldMatrix.ToXMMatrix());
            return System::Math::Vector3::FromXMVector(worldPos);
        }

        System::Math::Vector3 ComputeBoneForwardDirection(const System::Math::Matrix4x4& boneWorldMatrix) noexcept
        {
            const DirectX::XMVECTOR fwd = DirectX::XMVector3Normalize(
                DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f), boneWorldMatrix.ToXMMatrix()));
            return System::Math::Vector3::FromXMVector(fwd);
        }
    } // namespace

    void AnimationNotifySystem::ResetState()
    {
        m_previousActiveFlags.clear();
        m_activeRuntimeHitBoxes.clear();
        m_triggeredVFX.clear();
        m_triggeredAudio.clear();
        m_activeWeaponTrails.clear();
    }

    void AnimationNotifySystem::UpdateRuntimeNotifies(
        const AnimationClipTimeline& timeline,
        const Skeleton& skeleton,
        const Animator& animator,
        const System::Math::Matrix4x4& entityWorldMatrix,
        f32 currentFrame)
    {
        if (m_previousActiveFlags.size() != timeline.Events.size())
        {
            m_previousActiveFlags.assign(timeline.Events.size(), false);
        }

        m_activeRuntimeHitBoxes.clear();
        m_triggeredVFX.clear();
        m_triggeredAudio.clear();
        m_activeWeaponTrails.clear();

        for (std::size_t i = 0; i < timeline.Events.size(); ++i)
        {
            const auto& ev = timeline.Events[i];
            const bool isActive = (currentFrame >= static_cast<f32>(ev.StartFrame)) &&
                                  (currentFrame <= static_cast<f32>(ev.EndFrame));
            const bool wasActive = m_previousActiveFlags[i];

            if (isActive && !wasActive)
            {
                char msgBuf[512]{};
                switch (ev.Type)
                {
                case NotifyTrackType::HitBox:
                    std::snprintf(
                        msgBuf, sizeof(msgBuf),
                        "[HitBox ENTER] %s | Bone=%s Radius=%.2f Damage=x%.2f HitStop=%.3fs (Frame %.1f)",
                        ev.Name.c_str(),
                        ev.HitBox.BoneName.c_str(),
                        ev.HitBox.Radius,
                        ev.HitBox.DamageMultiplier,
                        ev.HitBox.HitStopSeconds,
                        currentFrame);
                    ENGINE_LOG_INFO("AnimationNotify", msgBuf);
                    break;
                case NotifyTrackType::VFX:
                {
                    const System::Math::Matrix4x4 boneWorld = animator.GetBoneWorldMatrix(
                        skeleton, ev.VFX.BoneName, entityWorldMatrix);
                    const System::Math::Vector3 worldPos = ComputeBoneOffsetWorldPosition(boneWorld, ev.VFX.LocalOffset);
                    m_triggeredVFX.push_back({ ev.VFX.VFXAssetPath, worldPos, ComputeBoneForwardDirection(boneWorld) });

                    std::snprintf(
                        msgBuf, sizeof(msgBuf),
                        "[VFX TRIGGER] %s | Bone=%s Asset=%s (Frame %.1f)",
                        ev.Name.c_str(),
                        ev.VFX.BoneName.c_str(),
                        ev.VFX.VFXAssetPath.c_str(),
                        currentFrame);
                    ENGINE_LOG_INFO("AnimationNotify", msgBuf);
                    break;
                }
                case NotifyTrackType::Audio:
                    m_triggeredAudio.push_back({ ev.Audio.AudioAssetPath, ev.Audio.Volume });
                    std::snprintf(
                        msgBuf, sizeof(msgBuf),
                        "[Audio TRIGGER] %s | Asset=%s Volume=%.2f (Frame %.1f)",
                        ev.Name.c_str(),
                        ev.Audio.AudioAssetPath.c_str(),
                        ev.Audio.Volume,
                        currentFrame);
                    ENGINE_LOG_INFO("AnimationNotify", msgBuf);
                    break;
                default:
                    ENGINE_LOG_INFO("AnimationNotify", "[Custom ENTER] " + ev.Name);
                    break;
                }
            }
            else if (!isActive && wasActive && ev.Type == NotifyTrackType::HitBox)
            {
                ENGINE_LOG_DEBUG("AnimationNotify", "[HitBox EXIT] " + ev.Name);
            }

            // Record weapon ribbon trail sample from SwordBase -> SwordTip bones while active
            // (Particle bursts fire once on ENTER above so 1 swing stays crisp at ~10-15 particles)
            if (isActive && ev.Type == NotifyTrackType::VFX && ev.VFX.EnableWeaponTrail)
            {
                System::Math::Vector3 baseWS{};
                System::Math::Vector3 tipWS{};
                if (skeleton.FindBoneIndex("SwordBase") >= 0 && skeleton.FindBoneIndex("SwordTip") >= 0)
                {
                    const System::Math::Matrix4x4 baseMat = animator.GetBoneWorldMatrix(skeleton, "SwordBase", entityWorldMatrix);
                    const System::Math::Matrix4x4 tipMat = animator.GetBoneWorldMatrix(skeleton, "SwordTip", entityWorldMatrix);
                    baseWS = { baseMat.M._41, baseMat.M._42, baseMat.M._43 };
                    tipWS = { tipMat.M._41, tipMat.M._42, tipMat.M._43 };
                }
                else
                {
                    const System::Math::Matrix4x4 handMat = animator.GetBoneWorldMatrix(skeleton, ev.VFX.BoneName, entityWorldMatrix);
                    baseWS = ComputeBoneOffsetWorldPosition(handMat, { 0.0f, 0.0f, 0.24f });
                    tipWS = ComputeBoneOffsetWorldPosition(handMat, { 0.0f, 0.0f, 1.15f });
                }

                ActiveTrailSample trail{};
                trail.SwordBaseWS = baseWS;
                trail.SwordTipWS = tipWS;
                trail.Color = ev.VFX.TrailColor;
                trail.WidthScale = ev.VFX.TrailWidthScale;
                trail.EmissiveIntensity = ev.VFX.TrailEmissiveIntensity;
                m_activeWeaponTrails.push_back(trail);
            }

            if (isActive && ev.Type == NotifyTrackType::HitBox)
            {
                const System::Math::Matrix4x4 basisWorld = ev.HitBox.AttachToBone
                    ? animator.GetBoneWorldMatrix(skeleton, ev.HitBox.BoneName, entityWorldMatrix)
                    : entityWorldMatrix;
                ActiveHitBoxVolume vol{};
                vol.SourceEventIndex = static_cast<i32>(i);
                vol.EventName = ev.Name;
                vol.BoneName = ev.HitBox.BoneName;
                vol.Shape = ev.HitBox.Shape;
                vol.BoneWorldMatrix = basisWorld;
                vol.WorldCenter = ComputeBoneOffsetWorldPosition(basisWorld, ev.HitBox.LocalOffset);
                vol.Radius = ev.HitBox.Radius;
                vol.CapsuleHalfHeight = ev.HitBox.CapsuleHalfHeight;
                vol.BoxHalfExtents = ev.HitBox.BoxHalfExtents;
                vol.FanAngleDegrees = ev.HitBox.FanAngleDegrees;
                vol.FanHeight = ev.HitBox.FanHeight;
                vol.DamageMultiplier = ev.HitBox.DamageMultiplier;
                vol.HitStopSeconds = ev.HitBox.HitStopSeconds;
                vol.KnockbackForce = ev.HitBox.KnockbackForce;
                vol.IsUnblockable = ev.HitBox.IsUnblockable;
                vol.HitVfxPath = ev.HitBox.HitVfxPath;
                vol.IsActive = true;
                m_activeRuntimeHitBoxes.push_back(std::move(vol));
            }

            m_previousActiveFlags[i] = isActive;
        }
    }

    std::vector<ActiveHitBoxVolume> AnimationNotifySystem::EvaluateHitBoxVolumes(
        const AnimationClipTimeline& timeline,
        const Skeleton& skeleton,
        const Animator& animator,
        const System::Math::Matrix4x4& entityWorldMatrix,
        f32 currentFrame,
        i32 selectedEventIndex)
    {
        std::vector<ActiveHitBoxVolume> volumes;
        for (std::size_t i = 0; i < timeline.Events.size(); ++i)
        {
            const auto& ev = timeline.Events[i];
            if (ev.Type != NotifyTrackType::HitBox)
            {
                continue;
            }

            const bool isActive = (currentFrame >= static_cast<f32>(ev.StartFrame)) &&
                                  (currentFrame <= static_cast<f32>(ev.EndFrame));
            const bool isSelected = (static_cast<i32>(i) == selectedEventIndex);
            if (!isActive && !isSelected)
            {
                continue;
            }

            const System::Math::Matrix4x4 basisWorld = ev.HitBox.AttachToBone
                ? animator.GetBoneWorldMatrix(skeleton, ev.HitBox.BoneName, entityWorldMatrix)
                : entityWorldMatrix;

            ActiveHitBoxVolume vol{};
            vol.SourceEventIndex = static_cast<i32>(i);
            vol.EventName = ev.Name;
            vol.BoneName = ev.HitBox.BoneName;
            vol.Shape = ev.HitBox.Shape;
            vol.BoneWorldMatrix = basisWorld;
            vol.WorldCenter = ComputeBoneOffsetWorldPosition(basisWorld, ev.HitBox.LocalOffset);
            vol.Radius = ev.HitBox.Radius;
            vol.CapsuleHalfHeight = ev.HitBox.CapsuleHalfHeight;
            vol.BoxHalfExtents = ev.HitBox.BoxHalfExtents;
            vol.FanAngleDegrees = ev.HitBox.FanAngleDegrees;
            vol.FanHeight = ev.HitBox.FanHeight;
            vol.DamageMultiplier = ev.HitBox.DamageMultiplier;
            vol.HitStopSeconds = ev.HitBox.HitStopSeconds;
            vol.KnockbackForce = ev.HitBox.KnockbackForce;
            vol.IsUnblockable = ev.HitBox.IsUnblockable;
            vol.HitVfxPath = ev.HitBox.HitVfxPath;
            vol.IsActive = isActive;
            volumes.push_back(std::move(vol));
        }
        return volumes;
    }
} // namespace Engine::Animation
