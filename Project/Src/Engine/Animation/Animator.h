#pragma once

#include "Engine/Animation/Skeleton.h"
#include "System/Core/Math.h"

#include <string>
#include <vector>

namespace Engine::Animation
{
    class Animator final
    {
    public:
        bool Enabled = false;
        std::string ActiveClipName = "Player_Slash_01";
        f32 CurrentTimeSeconds = 0.0f;
        f32 PlaybackSpeed = 1.0f;
        f32 TimeScale = 1.0f; // Modulated by HitStop (e.g. 0.05 during hit freeze)
        bool IsPlaying = false;
        bool Looping = true;

        void PlayClip(const std::string& clipName, bool loop, f32 startTimeSec = 0.0f);
        void CrossFadeTo(const std::string& clipName, f32 blendDurationSec, bool loop, f32 startTimeSec = 0.0f);
        void SetFrame(f32 frame, f32 frameRate = 60.0f);

        [[nodiscard]] f32 GetCurrentFrame(f32 frameRate = 60.0f) const noexcept
        {
            return CurrentTimeSeconds * frameRate;
        }
        [[nodiscard]] bool IsBlending() const noexcept { return m_blendDuration > 0.0f && m_blendElapsed < m_blendDuration; }

        // Advances playback & blend timers; returns true if a non-looping clip reached its end this frame.
        bool AdvanceTime(f32 deltaTimeSec, const AnimationClip* clip);

        // Evaluates pose matrices with optional crossfade blending for GPU skinning & bone queries.
        void EvaluatePose(const Skeleton& skeleton, const AnimationClip* clip);

        [[nodiscard]] const std::vector<System::Math::Matrix4x4>& GetBoneModelMatrices() const noexcept { return m_boneModelMatrices; }
        [[nodiscard]] const std::vector<System::Math::Matrix4x4>& GetSkinningMatrices() const noexcept { return m_skinningMatrices; }
        [[nodiscard]] bool HasEvaluatedPose() const noexcept { return !m_skinningMatrices.empty(); }

        [[nodiscard]] System::Math::Matrix4x4 GetBoneWorldMatrix(
            const Skeleton& skeleton,
            std::string_view boneName,
            const System::Math::Matrix4x4& entityWorldMatrix) const noexcept;

    private:
        struct LocalPoseSample
        {
            System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
            System::Math::Quaternion Rotation{ 0.0f, 0.0f, 0.0f, 1.0f };
            System::Math::Vector3 Scale{ 1.0f, 1.0f, 1.0f };
        };

        std::vector<LocalPoseSample> m_lastEvaluatedLocalPose;
        std::vector<LocalPoseSample> m_blendFromLocalPose;
        f32 m_blendElapsed = 0.0f;
        f32 m_blendDuration = 0.0f;

        std::vector<System::Math::Matrix4x4> m_boneModelMatrices;
        std::vector<System::Math::Matrix4x4> m_skinningMatrices;
    };
} // namespace Engine::Animation
