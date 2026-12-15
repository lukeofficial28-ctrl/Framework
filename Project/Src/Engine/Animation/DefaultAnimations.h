#pragma once

#include "Engine/Animation/Skeleton.h"

#include <vector>

namespace Engine::Animation
{
    namespace HumanoidBoneIndex
    {
        inline constexpr i32 kRoot      = 0;
        inline constexpr i32 kPelvis    = 1;
        inline constexpr i32 kSpine     = 2;
        inline constexpr i32 kHead      = 3;
        inline constexpr i32 kLeftArm   = 4;
        inline constexpr i32 kRightArm  = 5;
        inline constexpr i32 kRightHand = 6;
        inline constexpr i32 kLeftLeg   = 7;
        inline constexpr i32 kRightLeg  = 8;
        inline constexpr i32 kSwordBase = 9;
        inline constexpr i32 kSwordTip  = 10;
        inline constexpr u32 kCount     = 11;
    } // namespace HumanoidBoneIndex

    class ProceduralAnimationLibrary final
    {
    public:
        [[nodiscard]] static Skeleton CreateHumanoidSkeleton();
        [[nodiscard]] static AnimationClip CreatePlayerSlashClip();
        [[nodiscard]] static AnimationClip CreatePlayerSlash02Clip();
        [[nodiscard]] static AnimationClip CreatePlayerIdleClip();
        [[nodiscard]] static AnimationClip CreatePlayerRunClip();
        [[nodiscard]] static AnimationClip CreateEnemyAttackClip();
        [[nodiscard]] static AnimationClip CreateHitReactClip();
        [[nodiscard]] static std::vector<AnimationClip> CreateDefaultHumanoidClips();

        [[nodiscard]] static AnimationClipTimeline CreateDefaultSlashTimeline();
        [[nodiscard]] static AnimationClipTimeline CreateDefaultSlash02Timeline();
        [[nodiscard]] static AnimationClipTimeline CreateEnemyAttackTimeline();
    };
} // namespace Engine::Animation
