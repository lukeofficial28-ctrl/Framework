#include "Engine/Animation/Skeleton.h"

#include <DirectXMath.h>
#include <algorithm>

namespace Engine::Animation
{
    namespace
    {
        System::Math::Vector3 SampleVectorKeys(
            const std::vector<VectorKeyframe>& keys,
            f32 timeSec,
            const System::Math::Vector3& fallback) noexcept
        {
            if (keys.empty())
            {
                return fallback;
            }
            if (keys.size() == 1 || timeSec <= keys.front().TimeSeconds)
            {
                return keys.front().Value;
            }
            if (timeSec >= keys.back().TimeSeconds)
            {
                return keys.back().Value;
            }

            for (std::size_t i = 0; i + 1 < keys.size(); ++i)
            {
                const auto& k0 = keys[i];
                const auto& k1 = keys[i + 1];
                if (timeSec >= k0.TimeSeconds && timeSec <= k1.TimeSeconds)
                {
                    const f32 span = k1.TimeSeconds - k0.TimeSeconds;
                    const f32 alpha = (span > 1e-6f) ? ((timeSec - k0.TimeSeconds) / span) : 0.0f;
                    const DirectX::XMVECTOR v = DirectX::XMVectorLerp(
                        k0.Value.ToXMVector(), k1.Value.ToXMVector(), alpha);
                    return System::Math::Vector3::FromXMVector(v);
                }
            }
            return keys.back().Value;
        }

        System::Math::Quaternion SampleQuatKeys(
            const std::vector<QuatKeyframe>& keys,
            f32 timeSec,
            const System::Math::Quaternion& fallback) noexcept
        {
            if (keys.empty())
            {
                return fallback;
            }
            if (keys.size() == 1 || timeSec <= keys.front().TimeSeconds)
            {
                return keys.front().Value;
            }
            if (timeSec >= keys.back().TimeSeconds)
            {
                return keys.back().Value;
            }

            for (std::size_t i = 0; i + 1 < keys.size(); ++i)
            {
                const auto& k0 = keys[i];
                const auto& k1 = keys[i + 1];
                if (timeSec >= k0.TimeSeconds && timeSec <= k1.TimeSeconds)
                {
                    const f32 span = k1.TimeSeconds - k0.TimeSeconds;
                    const f32 alpha = (span > 1e-6f) ? ((timeSec - k0.TimeSeconds) / span) : 0.0f;
                    const DirectX::XMVECTOR q = DirectX::XMQuaternionSlerp(
                        k0.Value.ToXMVector(), k1.Value.ToXMVector(), alpha);
                    DirectX::XMFLOAT4 out{};
                    DirectX::XMStoreFloat4(&out, DirectX::XMQuaternionNormalize(q));
                    return { out.x, out.y, out.z, out.w };
                }
            }
            return keys.back().Value;
        }
    } // namespace

    void AnimationClip::SampleBoneLocal(
        i32 boneIndex,
        f32 timeSeconds,
        const SkeletonBone& bindBone,
        System::Math::Vector3& outPos,
        System::Math::Quaternion& outRot,
        System::Math::Vector3& outScale) const noexcept
    {
        outPos = bindBone.LocalBindPosition;
        outRot = bindBone.LocalBindRotation;
        outScale = bindBone.LocalBindScale;

        for (const auto& channel : Channels)
        {
            if (channel.BoneIndex == boneIndex ||
                (channel.BoneIndex < 0 && !channel.BoneName.empty() && channel.BoneName == bindBone.Name))
            {
                outPos = SampleVectorKeys(channel.Positions, timeSeconds, bindBone.LocalBindPosition);
                outRot = SampleQuatKeys(channel.Rotations, timeSeconds, bindBone.LocalBindRotation);
                outScale = SampleVectorKeys(channel.Scales, timeSeconds, bindBone.LocalBindScale);
                return;
            }
        }
    }
} // namespace Engine::Animation
