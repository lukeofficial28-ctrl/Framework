#include "Engine/Animation/Animator.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>

namespace Engine::Animation
{
    void Animator::PlayClip(const std::string& clipName, bool loop, f32 startTimeSec)
    {
        ActiveClipName = clipName;
        Looping = loop;
        CurrentTimeSeconds = std::max(startTimeSec, 0.0f);
        IsPlaying = true;
        m_blendDuration = 0.0f;
        m_blendElapsed = 0.0f;
    }

    void Animator::CrossFadeTo(const std::string& clipName, f32 blendDurationSec, bool loop, f32 startTimeSec)
    {
        if (blendDurationSec > 1e-4f && !m_lastEvaluatedLocalPose.empty())
        {
            m_blendFromLocalPose = m_lastEvaluatedLocalPose;
            m_blendDuration = blendDurationSec;
            m_blendElapsed = 0.0f;
        }
        else
        {
            m_blendDuration = 0.0f;
            m_blendElapsed = 0.0f;
        }

        ActiveClipName = clipName;
        Looping = loop;
        CurrentTimeSeconds = std::max(startTimeSec, 0.0f);
        IsPlaying = true;
    }

    void Animator::SetFrame(f32 frame, f32 frameRate)
    {
        const f32 safeRate = (frameRate > 0.0f) ? frameRate : 60.0f;
        CurrentTimeSeconds = std::max(frame, 0.0f) / safeRate;
        m_blendDuration = 0.0f;
        m_blendElapsed = 0.0f;
    }

    bool Animator::AdvanceTime(f32 deltaTimeSec, const AnimationClip* clip)
    {
        const f32 scaledDt = deltaTimeSec * PlaybackSpeed * TimeScale;

        if (m_blendDuration > 0.0f)
        {
            m_blendElapsed += scaledDt;
            if (m_blendElapsed >= m_blendDuration)
            {
                m_blendDuration = 0.0f;
                m_blendElapsed = 0.0f;
            }
        }

        if (!IsPlaying || !clip)
        {
            return false;
        }

        const f32 duration = std::max(clip->DurationSeconds, 1.0f / 60.0f);
        CurrentTimeSeconds += scaledDt;

        if (Looping)
        {
            if (CurrentTimeSeconds >= duration)
            {
                CurrentTimeSeconds = std::fmod(CurrentTimeSeconds, duration);
            }
            else if (CurrentTimeSeconds < 0.0f)
            {
                CurrentTimeSeconds = duration + std::fmod(CurrentTimeSeconds, duration);
            }
            return false;
        }

        if (CurrentTimeSeconds >= duration)
        {
            CurrentTimeSeconds = duration;
            IsPlaying = false;
            return true;
        }
        if (CurrentTimeSeconds < 0.0f)
        {
            CurrentTimeSeconds = 0.0f;
        }
        return false;
    }

    void Animator::EvaluatePose(const Skeleton& skeleton, const AnimationClip* clip)
    {
        const std::size_t boneCount = std::min<std::size_t>(skeleton.Bones.size(), kMaxBones);
        m_boneModelMatrices.resize(boneCount);
        m_skinningMatrices.resize(boneCount);
        m_lastEvaluatedLocalPose.resize(boneCount);

        if (boneCount == 0)
        {
            return;
        }

        const f32 sampleTime = clip
            ? std::clamp(CurrentTimeSeconds, 0.0f, std::max(clip->DurationSeconds, 0.0f))
            : 0.0f;

        const bool blending = (m_blendDuration > 1e-4f) &&
                              (m_blendElapsed < m_blendDuration) &&
                              (m_blendFromLocalPose.size() == boneCount);
        const f32 blendAlpha = blending ? std::clamp(m_blendElapsed / m_blendDuration, 0.0f, 1.0f) : 1.0f;

        std::vector<DirectX::XMMATRIX> rawBoneModels(boneCount, DirectX::XMMatrixIdentity());
        const DirectX::XMMATRIX rootRotY180 = DirectX::XMMatrixRotationY(DirectX::XM_PI);

        for (std::size_t i = 0; i < boneCount; ++i)
        {
            const SkeletonBone& bone = skeleton.Bones[i];

            System::Math::Vector3 pos = bone.LocalBindPosition;
            System::Math::Quaternion rot = bone.LocalBindRotation;
            System::Math::Vector3 scale = bone.LocalBindScale;

            if (clip)
            {
                clip->SampleBoneLocal(static_cast<i32>(i), sampleTime, bone, pos, rot, scale);
            }

            if (blending)
            {
                const auto& from = m_blendFromLocalPose[i];
                pos = System::Math::Vector3::FromXMVector(DirectX::XMVectorLerp(from.Position.ToXMVector(), pos.ToXMVector(), blendAlpha));
                scale = System::Math::Vector3::FromXMVector(DirectX::XMVectorLerp(from.Scale.ToXMVector(), scale.ToXMVector(), blendAlpha));
                const DirectX::XMVECTOR qBlend = DirectX::XMQuaternionNormalize(
                    DirectX::XMQuaternionSlerp(from.Rotation.ToXMVector(), rot.ToXMVector(), blendAlpha));
                DirectX::XMFLOAT4 qf{};
                DirectX::XMStoreFloat4(&qf, qBlend);
                rot = { qf.x, qf.y, qf.z, qf.w };
            }

            m_lastEvaluatedLocalPose[i] = { pos, rot, scale };

            const DirectX::XMMATRIX sMat = DirectX::XMMatrixScaling(scale.X, scale.Y, scale.Z);
            const DirectX::XMMATRIX rMat = DirectX::XMMatrixRotationQuaternion(
                DirectX::XMQuaternionNormalize(rot.ToXMVector()));
            const DirectX::XMMATRIX tMat = DirectX::XMMatrixTranslation(pos.X, pos.Y, pos.Z);
            const DirectX::XMMATRIX localMat = sMat * rMat * tMat;

            DirectX::XMMATRIX modelMat = localMat;
            if (bone.ParentIndex >= 0 && static_cast<std::size_t>(bone.ParentIndex) < i)
            {
                modelMat = localMat * rawBoneModels[static_cast<std::size_t>(bone.ParentIndex)];
            }
            rawBoneModels[i] = modelMat;

            const DirectX::XMMATRIX finalModelMat = skeleton.RotateRoot180Y
                ? (modelMat * rootRotY180)
                : modelMat;
            m_boneModelMatrices[i] = System::Math::Matrix4x4::FromXMMatrix(finalModelMat);

            const DirectX::XMMATRIX invBind = bone.InverseBindMatrix.ToXMMatrix();
            const DirectX::XMMATRIX skinMat = invBind * finalModelMat;
            m_skinningMatrices[i] = System::Math::Matrix4x4::FromXMMatrix(skinMat);
        }
    }

    System::Math::Matrix4x4 Animator::GetBoneWorldMatrix(
        const Skeleton& skeleton,
        std::string_view boneName,
        const System::Math::Matrix4x4& entityWorldMatrix) const noexcept
    {
        const i32 boneIdx = skeleton.FindBoneIndex(boneName);
        if (boneIdx < 0 || static_cast<std::size_t>(boneIdx) >= m_boneModelMatrices.size())
        {
            return entityWorldMatrix;
        }

        const DirectX::XMMATRIX boneModel = m_boneModelMatrices[static_cast<std::size_t>(boneIdx)].ToXMMatrix();
        const DirectX::XMMATRIX entityWorld = entityWorldMatrix.ToXMMatrix();
        return System::Math::Matrix4x4::FromXMMatrix(boneModel * entityWorld);
    }
} // namespace Engine::Animation
