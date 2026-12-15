#pragma once

#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"

#include <string>
#include <string_view>
#include <vector>

namespace Engine::Animation
{
    inline constexpr u32 kMaxBones = 128;

    struct SkeletonBone
    {
        std::string Name;
        i32 ParentIndex = -1;
        System::Math::Matrix4x4 InverseBindMatrix = System::Math::Matrix4x4::Identity();
        System::Math::Vector3 LocalBindPosition{ 0.0f, 0.0f, 0.0f };
        System::Math::Quaternion LocalBindRotation{ 0.0f, 0.0f, 0.0f, 1.0f };
        System::Math::Vector3 LocalBindScale{ 1.0f, 1.0f, 1.0f };
    };

    struct Skeleton
    {
        std::vector<SkeletonBone> Bones;
        // Skinned glTF assets exported from Blender/FrameworkDx12 face -Z in pure flipZ;
        // rotating the evaluated skeleton root by 180 deg around Y aligns them to +Z forward
        // while keeping static meshes (stage geometry & attached weapons) in pure flipZ.
        bool RotateRoot180Y = false;

        [[nodiscard]] bool HasBones() const noexcept { return !Bones.empty(); }

        [[nodiscard]] i32 FindBoneIndex(std::string_view boneName) const noexcept
        {
            for (std::size_t i = 0; i < Bones.size(); ++i)
            {
                if (Bones[i].Name == boneName)
                {
                    return static_cast<i32>(i);
                }
            }
            return -1;
        }
    };

    struct VectorKeyframe
    {
        f32 TimeSeconds = 0.0f;
        System::Math::Vector3 Value{ 0.0f, 0.0f, 0.0f };
    };

    struct QuatKeyframe
    {
        f32 TimeSeconds = 0.0f;
        System::Math::Quaternion Value{ 0.0f, 0.0f, 0.0f, 1.0f };
    };

    struct AnimationChannel
    {
        i32 BoneIndex = -1;
        std::string BoneName;
        std::vector<VectorKeyframe> Positions;
        std::vector<QuatKeyframe> Rotations;
        std::vector<VectorKeyframe> Scales;
    };

    struct AnimationClip
    {
        std::string Name;
        f32 FrameRate = 60.0f;
        f32 DurationSeconds = 1.0f;
        i32 TotalFrames = 60;
        bool Looping = false;
        std::vector<AnimationChannel> Channels;

        void SampleBoneLocal(
            i32 boneIndex,
            f32 timeSeconds,
            const SkeletonBone& bindBone,
            System::Math::Vector3& outPos,
            System::Math::Quaternion& outRot,
            System::Math::Vector3& outScale) const noexcept;
    };

    enum class NotifyTrackType : u8
    {
        HitBox = 0,
        VFX,
        Audio,
        CustomEvent
    };

    enum class HitBoxShape : u8
    {
        Sphere = 0,
        Capsule,
        Box,
        Fan
    };

    struct HitBoxNotifyData
    {
        std::string BoneName = "RightHand";
        bool AttachToBone = true; // false => Character root local space
        HitBoxShape Shape = HitBoxShape::Capsule;
        System::Math::Vector3 LocalOffset{ 0.0f, 0.0f, 0.45f };
        f32 Radius = 0.35f;
        f32 CapsuleHalfHeight = 0.40f;
        System::Math::Vector3 BoxHalfExtents{ 0.55f, 0.55f, 0.75f };
        f32 FanAngleDegrees = 110.0f;
        f32 FanHeight = 1.60f;
        f32 DamageMultiplier = 1.5f;
        f32 HitStopSeconds = 0.08f;
        f32 KnockbackForce = 6.0f;
        bool IsUnblockable = false;
        std::string HitVfxPath;
    };

    struct ActionPhaseTimeline
    {
        i32 WindupEndFrame = 14;       // Yellow: [0 .. WindupEndFrame]
        i32 ActiveEndFrame = 34;       // Orange: [WindupEndFrame .. ActiveEndFrame], Blue Recovery: [ActiveEndFrame .. TotalFrames]
        i32 StepStartFrame = 10;       // Green: forward step lunge
        i32 StepEndFrame = 22;
        f32 StepSpeed = 0.0f;
        i32 CancelStartFrame = 28;     // Cyan: combo/dodge cancel window
        i32 CancelEndFrame = 54;
        i32 InvincibleStartFrame = 0;  // Purple: i-frame window
        i32 InvincibleEndFrame = 0;
    };

    struct VFXNotifyData
    {
        std::string BoneName = "RightHand";
        System::Math::Vector3 LocalOffset{ 0.0f, 0.0f, 0.4f };
        std::string VFXAssetPath = "Assets/VFX/vfx_slash_arc.json";
        bool EnableWeaponTrail = false;
        System::Math::Vector4 TrailColor{ 0.22f, 0.84f, 1.0f, 0.78f };
        f32 TrailWidthScale = 0.78f;
        f32 TrailEmissiveIntensity = 1.45f;
    };

    struct AudioNotifyData
    {
        std::string AudioAssetPath = "Assets/Audio/se_sword_slash.wav";
        f32 Volume = 0.85f;
    };

    struct AnimationNotifyEvent
    {
        std::string Name;
        NotifyTrackType Type = NotifyTrackType::HitBox;
        i32 StartFrame = 0;
        i32 EndFrame = 10;
        HitBoxNotifyData HitBox{};
        VFXNotifyData VFX{};
        AudioNotifyData Audio{};
    };

    struct AnimationClipTimeline
    {
        std::string ClipName = "Player_Slash_01";
        i32 FrameRate = 60;
        i32 TotalFrames = 60;
        ActionPhaseTimeline Phases{};
        std::vector<AnimationNotifyEvent> Events;
    };
} // namespace Engine::Animation
