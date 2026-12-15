#pragma once

#include "Engine/Animation/Skeleton.h"
#include "Engine/Animation/Animator.h"
#include "System/Core/Math.h"

#include <string>
#include <vector>

namespace Engine::Animation
{
    struct ActiveHitBoxVolume
    {
        i32 SourceEventIndex = -1;
        std::string EventName;
        std::string BoneName;
        HitBoxShape Shape = HitBoxShape::Capsule;
        System::Math::Vector3 WorldCenter{ 0.0f, 0.0f, 0.0f };
        System::Math::Matrix4x4 BoneWorldMatrix = System::Math::Matrix4x4::Identity();
        f32 Radius = 0.35f;
        f32 CapsuleHalfHeight = 0.0f;
        System::Math::Vector3 BoxHalfExtents{ 0.55f, 0.55f, 0.75f };
        f32 FanAngleDegrees = 110.0f;
        f32 FanHeight = 1.60f;
        f32 DamageMultiplier = 1.0f;
        f32 HitStopSeconds = 0.08f;
        f32 KnockbackForce = 6.0f;
        bool IsUnblockable = false;
        std::string HitVfxPath;
        bool IsActive = false;
    };

    struct TriggeredVFXEvent
    {
        std::string AssetPath;
        System::Math::Vector3 WorldPosition{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Direction{ 0.0f, 1.0f, 0.0f };
    };

    struct TriggeredAudioEvent
    {
        std::string AssetPath;
        f32 Volume = 1.0f;
    };

    struct ActiveTrailSample
    {
        System::Math::Vector3 SwordBaseWS{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 SwordTipWS{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector4 Color{ 0.30f, 0.88f, 1.0f, 0.95f };
        f32 WidthScale = 1.0f;
        f32 EmissiveIntensity = 3.2f;
    };

    class AnimationNotifySystem final
    {
    public:
        void ResetState();

        void UpdateRuntimeNotifies(
            const AnimationClipTimeline& timeline,
            const Skeleton& skeleton,
            const Animator& animator,
            const System::Math::Matrix4x4& entityWorldMatrix,
            f32 currentFrame);

        [[nodiscard]] static std::vector<ActiveHitBoxVolume> EvaluateHitBoxVolumes(
            const AnimationClipTimeline& timeline,
            const Skeleton& skeleton,
            const Animator& animator,
            const System::Math::Matrix4x4& entityWorldMatrix,
            f32 currentFrame,
            i32 selectedEventIndex = -1);

        [[nodiscard]] const std::vector<ActiveHitBoxVolume>& GetActiveRuntimeHitBoxes() const noexcept
        {
            return m_activeRuntimeHitBoxes;
        }
        [[nodiscard]] const std::vector<TriggeredVFXEvent>& GetTriggeredVFXThisFrame() const noexcept
        {
            return m_triggeredVFX;
        }
        [[nodiscard]] const std::vector<TriggeredAudioEvent>& GetTriggeredAudioThisFrame() const noexcept
        {
            return m_triggeredAudio;
        }
        [[nodiscard]] const std::vector<ActiveTrailSample>& GetActiveWeaponTrailsThisFrame() const noexcept
        {
            return m_activeWeaponTrails;
        }

    private:
        std::vector<bool> m_previousActiveFlags;
        std::vector<ActiveHitBoxVolume> m_activeRuntimeHitBoxes;
        std::vector<TriggeredVFXEvent> m_triggeredVFX;
        std::vector<TriggeredAudioEvent> m_triggeredAudio;
        std::vector<ActiveTrailSample> m_activeWeaponTrails;
    };
} // namespace Engine::Animation
