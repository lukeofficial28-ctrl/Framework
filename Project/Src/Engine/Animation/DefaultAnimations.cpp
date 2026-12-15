#include "Engine/Animation/DefaultAnimations.h"

#include <DirectXMath.h>
#include <cmath>
#include <numbers>

namespace Engine::Animation
{
    namespace
    {
        System::Math::Quaternion EulerDegToQuat(f32 pitchDeg, f32 yawDeg, f32 rollDeg) noexcept
        {
            const DirectX::XMMATRIX rotMat =
                DirectX::XMMatrixRotationX(DirectX::XMConvertToRadians(pitchDeg)) *
                DirectX::XMMatrixRotationY(DirectX::XMConvertToRadians(yawDeg)) *
                DirectX::XMMatrixRotationZ(DirectX::XMConvertToRadians(rollDeg));
            const DirectX::XMVECTOR q = DirectX::XMQuaternionNormalize(DirectX::XMQuaternionRotationMatrix(rotMat));
            DirectX::XMFLOAT4 out{};
            DirectX::XMStoreFloat4(&out, q);
            return { out.x, out.y, out.z, out.w };
        }

        void ComputeInverseBindMatrices(Skeleton& skeleton)
        {
            std::vector<DirectX::XMMATRIX> bindModelMats(skeleton.Bones.size());
            for (std::size_t i = 0; i < skeleton.Bones.size(); ++i)
            {
                auto& bone = skeleton.Bones[i];
                const DirectX::XMMATRIX s = DirectX::XMMatrixScaling(
                    bone.LocalBindScale.X, bone.LocalBindScale.Y, bone.LocalBindScale.Z);
                const DirectX::XMMATRIX r = DirectX::XMMatrixRotationQuaternion(
                    DirectX::XMQuaternionNormalize(bone.LocalBindRotation.ToXMVector()));
                const DirectX::XMMATRIX t = DirectX::XMMatrixTranslation(
                    bone.LocalBindPosition.X, bone.LocalBindPosition.Y, bone.LocalBindPosition.Z);
                const DirectX::XMMATRIX local = s * r * t;

                if (bone.ParentIndex >= 0 && static_cast<std::size_t>(bone.ParentIndex) < i)
                {
                    bindModelMats[i] = local * bindModelMats[static_cast<std::size_t>(bone.ParentIndex)];
                }
                else
                {
                    bindModelMats[i] = local;
                }

                DirectX::XMVECTOR det{};
                const DirectX::XMMATRIX invBind = DirectX::XMMatrixInverse(&det, bindModelMats[i]);
                bone.InverseBindMatrix = System::Math::Matrix4x4::FromXMMatrix(invBind);
            }
        }

        AnimationChannel& AddOrGetChannel(AnimationClip& clip, i32 boneIndex, const char* boneName)
        {
            for (auto& ch : clip.Channels)
            {
                if (ch.BoneIndex == boneIndex)
                {
                    return ch;
                }
            }
            AnimationChannel ch{};
            ch.BoneIndex = boneIndex;
            ch.BoneName = boneName;
            clip.Channels.push_back(std::move(ch));
            return clip.Channels.back();
        }
    } // namespace

    Skeleton ProceduralAnimationLibrary::CreateHumanoidSkeleton()
    {
        using namespace HumanoidBoneIndex;

        Skeleton skel;
        skel.Bones.resize(kCount);

        auto setBone = [&](i32 idx, const char* name, i32 parent, const System::Math::Vector3& localPos)
        {
            auto& b = skel.Bones[static_cast<std::size_t>(idx)];
            b.Name = name;
            b.ParentIndex = parent;
            b.LocalBindPosition = localPos;
            b.LocalBindRotation = { 0.0f, 0.0f, 0.0f, 1.0f };
            b.LocalBindScale = { 1.0f, 1.0f, 1.0f };
        };

        // Grounded at Y=0, approx 1.80m tall, facing +Z
        setBone(kRoot,      "Root",      -1,       {  0.00f,  0.00f,  0.00f });
        setBone(kPelvis,    "Pelvis",    kRoot,    {  0.00f,  0.88f,  0.00f });
        setBone(kSpine,     "Spine",     kPelvis,  {  0.00f,  0.14f,  0.00f });
        setBone(kHead,      "Head",      kSpine,   {  0.00f,  0.50f,  0.00f });
        setBone(kLeftArm,   "LeftArm",   kSpine,   { -0.36f,  0.38f,  0.00f });
        setBone(kRightArm,  "RightArm",  kSpine,   {  0.36f,  0.38f,  0.00f });
        setBone(kRightHand, "RightHand", kRightArm,{  0.02f, -0.44f,  0.06f });
        setBone(kLeftLeg,   "LeftLeg",   kPelvis,   { -0.14f, -0.08f,  0.00f });
        setBone(kRightLeg,  "RightLeg",  kPelvis,   {  0.14f, -0.08f,  0.00f });
        setBone(kSwordBase, "SwordBase", kRightHand,{  0.00f,  0.00f,  0.24f });
        setBone(kSwordTip,  "SwordTip",  kRightHand,{  0.00f,  0.00f,  1.15f });

        ComputeInverseBindMatrices(skel);
        return skel;
    }

    AnimationClip ProceduralAnimationLibrary::CreatePlayerSlashClip()
    {
        using namespace HumanoidBoneIndex;

        AnimationClip clip{};
        clip.Name = "Player_Slash_01";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 60;
        clip.DurationSeconds = 1.0f;
        clip.Looping = false;

        auto fToSec = [](f32 frame) { return frame / 60.0f; };

        // Pelvis: slight lunge forward + twist into the slash
        {
            auto& ch = AddOrGetChannel(clip, kPelvis, "Pelvis");
            ch.Positions =
            {
                { fToSec(0.0f),  { 0.00f, 0.88f,  0.00f } },
                { fToSec(14.0f), { 0.03f, 0.83f, -0.12f } },
                { fToSec(24.0f), { 0.00f, 0.80f,  0.22f } },
                { fToSec(36.0f), {-0.02f, 0.84f,  0.18f } },
                { fToSec(60.0f), { 0.00f, 0.88f,  0.00f } }
            };
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,   0.0f, 0.0f) },
                { fToSec(14.0f), EulerDegToQuat( -6.0f,  35.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat( 10.0f, -40.0f, 0.0f) },
                { fToSec(38.0f), EulerDegToQuat(  6.0f, -25.0f, 0.0f) },
                { fToSec(60.0f), EulerDegToQuat(  0.0f,   0.0f, 0.0f) }
            };
        }

        // Spine: exaggerated upper-body windup -> fast horizontal slash -> follow-through
        {
            auto& ch = AddOrGetChannel(clip, kSpine, "Spine");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,   0.0f,   0.0f) },
                { fToSec(14.0f), EulerDegToQuat( -8.0f,  42.0f,  -8.0f) },
                { fToSec(22.0f), EulerDegToQuat( 16.0f, -10.0f,   6.0f) },
                { fToSec(30.0f), EulerDegToQuat( 12.0f, -55.0f,  10.0f) },
                { fToSec(44.0f), EulerDegToQuat(  4.0f, -30.0f,   4.0f) },
                { fToSec(60.0f), EulerDegToQuat(  0.0f,   0.0f,   0.0f) }
            };
        }

        // Head: keep gaze focused toward front target (+Z)
        {
            auto& ch = AddOrGetChannel(clip, kHead, "Head");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 0.0f,   0.0f, 0.0f) },
                { fToSec(14.0f), EulerDegToQuat( 6.0f, -55.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat(-8.0f,  45.0f, 0.0f) },
                { fToSec(34.0f), EulerDegToQuat(-4.0f,  60.0f, 0.0f) },
                { fToSec(60.0f), EulerDegToQuat( 0.0f,   0.0f, 0.0f) }
            };
        }

        // RightArm: raise high back-right -> sweeping horizontal slash across front -> follow-through left
        {
            auto& ch = AddOrGetChannel(clip, kRightArm, "RightArm");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( -15.0f,   0.0f,  -8.0f) },
                { fToSec(14.0f), EulerDegToQuat(-125.0f,  28.0f, -35.0f) },
                { fToSec(20.0f), EulerDegToQuat( -88.0f,  15.0f, -15.0f) },
                { fToSec(28.0f), EulerDegToQuat( -75.0f, -72.0f,  20.0f) },
                { fToSec(38.0f), EulerDegToQuat( -48.0f, -80.0f,  18.0f) },
                { fToSec(60.0f), EulerDegToQuat( -15.0f,   0.0f,  -8.0f) }
            };
        }

        // RightHand (sword grip): wrist cock during windup, snap forward during active slash
        {
            auto& ch = AddOrGetChannel(clip, kRightHand, "RightHand");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 10.0f,   0.0f,   0.0f) },
                { fToSec(14.0f), EulerDegToQuat(-35.0f,  20.0f, -20.0f) },
                { fToSec(22.0f), EulerDegToQuat( 25.0f, -15.0f,  25.0f) },
                { fToSec(32.0f), EulerDegToQuat( 35.0f, -35.0f,  35.0f) },
                { fToSec(60.0f), EulerDegToQuat( 10.0f,   0.0f,   0.0f) }
            };
        }

        // LeftArm: counterbalance swing
        {
            auto& ch = AddOrGetChannel(clip, kLeftArm, "LeftArm");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(-10.0f,  0.0f,  8.0f) },
                { fToSec(14.0f), EulerDegToQuat(-50.0f, 35.0f, 20.0f) },
                { fToSec(28.0f), EulerDegToQuat( 40.0f,-25.0f, 25.0f) },
                { fToSec(60.0f), EulerDegToQuat(-10.0f,  0.0f,  8.0f) }
            };
        }

        // Legs: step forward with right leg during strike
        {
            auto& chL = AddOrGetChannel(clip, kLeftLeg, "LeftLeg");
            chL.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f, 0.0f, 0.0f) },
                { fToSec(14.0f), EulerDegToQuat(-14.0f, 0.0f, 0.0f) },
                { fToSec(26.0f), EulerDegToQuat( 24.0f, 0.0f, 0.0f) },
                { fToSec(60.0f), EulerDegToQuat(  0.0f, 0.0f, 0.0f) }
            };

            auto& chR = AddOrGetChannel(clip, kRightLeg, "RightLeg");
            chR.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f, 0.0f, 0.0f) },
                { fToSec(14.0f), EulerDegToQuat( 18.0f, 0.0f, 0.0f) },
                { fToSec(26.0f), EulerDegToQuat(-24.0f, 0.0f, 0.0f) },
                { fToSec(60.0f), EulerDegToQuat(  0.0f, 0.0f, 0.0f) }
            };
        }

        return clip;
    }

    AnimationClip ProceduralAnimationLibrary::CreatePlayerIdleClip()
    {
        using namespace HumanoidBoneIndex;

        AnimationClip clip{};
        clip.Name = "Player_Idle";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 120;
        clip.DurationSeconds = 2.0f;
        clip.Looping = true;

        auto& pelvis = AddOrGetChannel(clip, kPelvis, "Pelvis");
        pelvis.Positions =
        {
            { 0.0f, { 0.0f, 0.88f, 0.0f } },
            { 1.0f, { 0.0f, 0.905f, 0.0f } },
            { 2.0f, { 0.0f, 0.88f, 0.0f } }
        };

        auto& spine = AddOrGetChannel(clip, kSpine, "Spine");
        spine.Rotations =
        {
            { 0.0f, EulerDegToQuat( 1.5f, -4.0f, 0.0f) },
            { 1.0f, EulerDegToQuat(-1.5f,  4.0f, 0.0f) },
            { 2.0f, EulerDegToQuat( 1.5f, -4.0f, 0.0f) }
        };

        auto& rightArm = AddOrGetChannel(clip, kRightArm, "RightArm");
        rightArm.Rotations =
        {
            { 0.0f, EulerDegToQuat(-18.0f, 0.0f, -6.0f) },
            { 1.0f, EulerDegToQuat(-12.0f, 0.0f, -10.0f) },
            { 2.0f, EulerDegToQuat(-18.0f, 0.0f, -6.0f) }
        };

        auto& leftArm = AddOrGetChannel(clip, kLeftArm, "LeftArm");
        leftArm.Rotations =
        {
            { 0.0f, EulerDegToQuat(-8.0f, 0.0f,  6.0f) },
            { 1.0f, EulerDegToQuat(-4.0f, 0.0f, 10.0f) },
            { 2.0f, EulerDegToQuat(-8.0f, 0.0f,  6.0f) }
        };

        return clip;
    }

    AnimationClip ProceduralAnimationLibrary::CreatePlayerRunClip()
    {
        using namespace HumanoidBoneIndex;

        AnimationClip clip{};
        clip.Name = "Player_Run";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 36;
        clip.DurationSeconds = 0.6f;
        clip.Looping = true;

        auto& pelvis = AddOrGetChannel(clip, kPelvis, "Pelvis");
        pelvis.Positions =
        {
            { 0.00f, { 0.0f, 0.85f, 0.0f } },
            { 0.15f, { 0.0f, 0.92f, 0.0f } },
            { 0.30f, { 0.0f, 0.85f, 0.0f } },
            { 0.45f, { 0.0f, 0.92f, 0.0f } },
            { 0.60f, { 0.0f, 0.85f, 0.0f } }
        };

        auto& spine = AddOrGetChannel(clip, kSpine, "Spine");
        spine.Rotations =
        {
            { 0.00f, EulerDegToQuat(14.0f,  10.0f, 0.0f) },
            { 0.30f, EulerDegToQuat(14.0f, -10.0f, 0.0f) },
            { 0.60f, EulerDegToQuat(14.0f,  10.0f, 0.0f) }
        };

        auto& leftLeg = AddOrGetChannel(clip, kLeftLeg, "LeftLeg");
        leftLeg.Rotations =
        {
            { 0.00f, EulerDegToQuat(-38.0f, 0.0f, 0.0f) },
            { 0.30f, EulerDegToQuat( 38.0f, 0.0f, 0.0f) },
            { 0.60f, EulerDegToQuat(-38.0f, 0.0f, 0.0f) }
        };

        auto& rightLeg = AddOrGetChannel(clip, kRightLeg, "RightLeg");
        rightLeg.Rotations =
        {
            { 0.00f, EulerDegToQuat( 38.0f, 0.0f, 0.0f) },
            { 0.30f, EulerDegToQuat(-38.0f, 0.0f, 0.0f) },
            { 0.60f, EulerDegToQuat( 38.0f, 0.0f, 0.0f) }
        };

        auto& leftArm = AddOrGetChannel(clip, kLeftArm, "LeftArm");
        leftArm.Rotations =
        {
            { 0.00f, EulerDegToQuat( 30.0f, 0.0f,  8.0f) },
            { 0.30f, EulerDegToQuat(-35.0f, 0.0f,  8.0f) },
            { 0.60f, EulerDegToQuat( 30.0f, 0.0f,  8.0f) }
        };

        auto& rightArm = AddOrGetChannel(clip, kRightArm, "RightArm");
        rightArm.Rotations =
        {
            { 0.00f, EulerDegToQuat(-25.0f, 0.0f, -12.0f) },
            { 0.30f, EulerDegToQuat( 20.0f, 0.0f, -12.0f) },
            { 0.60f, EulerDegToQuat(-25.0f, 0.0f, -12.0f) }
        };

        return clip;
    }

    AnimationClip ProceduralAnimationLibrary::CreatePlayerSlash02Clip()
    {
        using namespace HumanoidBoneIndex;

        // 2nd Combo Hit: Rising diagonal slash (lower-left -> upper-right)
        AnimationClip clip{};
        clip.Name = "Player_Slash_02";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 54;
        clip.DurationSeconds = 0.90f;
        clip.Looping = false;

        auto fToSec = [](f32 frame) { return frame / 60.0f; };

        {
            auto& ch = AddOrGetChannel(clip, kPelvis, "Pelvis");
            ch.Positions =
            {
                { fToSec(0.0f),  { 0.00f, 0.84f,  0.00f } },
                { fToSec(12.0f), {-0.04f, 0.76f,  0.08f } },
                { fToSec(24.0f), { 0.02f, 0.94f,  0.32f } },
                { fToSec(36.0f), { 0.02f, 0.90f,  0.22f } },
                { fToSec(54.0f), { 0.00f, 0.88f,  0.00f } }
            };
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 6.0f, -30.0f, 0.0f) },
                { fToSec(12.0f), EulerDegToQuat(16.0f, -50.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat(-14.0f, 45.0f, 0.0f) },
                { fToSec(38.0f), EulerDegToQuat(-8.0f,  30.0f, 0.0f) },
                { fToSec(54.0f), EulerDegToQuat( 0.0f,   0.0f, 0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kSpine, "Spine");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 10.0f, -35.0f,  8.0f) },
                { fToSec(12.0f), EulerDegToQuat( 22.0f, -55.0f, 14.0f) },
                { fToSec(24.0f), EulerDegToQuat(-20.0f,  55.0f,-14.0f) },
                { fToSec(38.0f), EulerDegToQuat(-10.0f,  35.0f, -8.0f) },
                { fToSec(54.0f), EulerDegToQuat(  0.0f,   0.0f,  0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kHead, "Head");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(-4.0f,  45.0f, 0.0f) },
                { fToSec(12.0f), EulerDegToQuat(-8.0f,  60.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat(12.0f, -55.0f, 0.0f) },
                { fToSec(54.0f), EulerDegToQuat( 0.0f,   0.0f, 0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kRightArm, "RightArm");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( -40.0f, -65.0f,  20.0f) },
                { fToSec(12.0f), EulerDegToQuat( -22.0f, -85.0f,  35.0f) },
                { fToSec(22.0f), EulerDegToQuat(-110.0f,   5.0f, -20.0f) },
                { fToSec(30.0f), EulerDegToQuat(-148.0f,  48.0f, -40.0f) },
                { fToSec(54.0f), EulerDegToQuat( -15.0f,   0.0f,  -8.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kRightHand, "RightHand");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 30.0f, -25.0f,  25.0f) },
                { fToSec(12.0f), EulerDegToQuat( 40.0f, -35.0f,  40.0f) },
                { fToSec(24.0f), EulerDegToQuat(-25.0f,  25.0f, -25.0f) },
                { fToSec(54.0f), EulerDegToQuat( 10.0f,   0.0f,   0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kLeftArm, "LeftArm");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 30.0f, -15.0f, 15.0f) },
                { fToSec(12.0f), EulerDegToQuat( 45.0f, -25.0f, 22.0f) },
                { fToSec(24.0f), EulerDegToQuat(-45.0f,  35.0f, 25.0f) },
                { fToSec(54.0f), EulerDegToQuat(-10.0f,   0.0f,  8.0f) }
            };
        }

        {
            auto& chL = AddOrGetChannel(clip, kLeftLeg, "LeftLeg");
            chL.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 15.0f, 0.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat(-28.0f, 0.0f, 0.0f) },
                { fToSec(54.0f), EulerDegToQuat(  0.0f, 0.0f, 0.0f) }
            };
            auto& chR = AddOrGetChannel(clip, kRightLeg, "RightLeg");
            chR.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(-15.0f, 0.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat( 28.0f, 0.0f, 0.0f) },
                { fToSec(54.0f), EulerDegToQuat(  0.0f, 0.0f, 0.0f) }
            };
        }

        return clip;
    }

    AnimationClip ProceduralAnimationLibrary::CreateEnemyAttackClip()
    {
        using namespace HumanoidBoneIndex;

        // Telegraphed overhead heavy cleave (0..32F telegraph, 33..46F active strike, 47..70F recovery)
        AnimationClip clip{};
        clip.Name = "Enemy_Attack_01";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 70;
        clip.DurationSeconds = 70.0f / 60.0f;
        clip.Looping = false;

        auto fToSec = [](f32 frame) { return frame / 60.0f; };

        {
            auto& ch = AddOrGetChannel(clip, kPelvis, "Pelvis");
            ch.Positions =
            {
                { fToSec(0.0f),  { 0.0f, 0.88f,  0.00f } },
                { fToSec(26.0f), { 0.0f, 0.96f, -0.18f } },
                { fToSec(38.0f), { 0.0f, 0.78f,  0.30f } },
                { fToSec(50.0f), { 0.0f, 0.80f,  0.22f } },
                { fToSec(70.0f), { 0.0f, 0.88f,  0.00f } }
            };
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,  0.0f, 0.0f) },
                { fToSec(26.0f), EulerDegToQuat(-18.0f, 20.0f, 0.0f) },
                { fToSec(38.0f), EulerDegToQuat( 26.0f,-22.0f, 0.0f) },
                { fToSec(70.0f), EulerDegToQuat(  0.0f,  0.0f, 0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kSpine, "Spine");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,  0.0f, 0.0f) },
                { fToSec(26.0f), EulerDegToQuat(-24.0f, 25.0f, 0.0f) },
                { fToSec(38.0f), EulerDegToQuat( 35.0f,-28.0f, 0.0f) },
                { fToSec(52.0f), EulerDegToQuat( 24.0f,-18.0f, 0.0f) },
                { fToSec(70.0f), EulerDegToQuat(  0.0f,  0.0f, 0.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kRightArm, "RightArm");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( -15.0f,  0.0f, -10.0f) },
                { fToSec(26.0f), EulerDegToQuat(-168.0f, 15.0f, -15.0f) },
                { fToSec(34.0f), EulerDegToQuat(-135.0f,  8.0f,  -8.0f) },
                { fToSec(42.0f), EulerDegToQuat( -20.0f,-20.0f,   5.0f) },
                { fToSec(54.0f), EulerDegToQuat( -12.0f,-12.0f,   0.0f) },
                { fToSec(70.0f), EulerDegToQuat( -15.0f,  0.0f, -10.0f) }
            };
        }

        {
            auto& ch = AddOrGetChannel(clip, kRightHand, "RightHand");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat( 10.0f, 0.0f, 0.0f) },
                { fToSec(26.0f), EulerDegToQuat(-40.0f, 0.0f, 0.0f) },
                { fToSec(42.0f), EulerDegToQuat( 45.0f, 0.0f, 0.0f) },
                { fToSec(70.0f), EulerDegToQuat( 10.0f, 0.0f, 0.0f) }
            };
        }

        return clip;
    }

    AnimationClip ProceduralAnimationLibrary::CreateHitReactClip()
    {
        using namespace HumanoidBoneIndex;

        AnimationClip clip{};
        clip.Name = "Hit_React";
        clip.FrameRate = 60.0f;
        clip.TotalFrames = 24;
        clip.DurationSeconds = 0.40f;
        clip.Looping = false;

        auto fToSec = [](f32 frame) { return frame / 60.0f; };

        {
            auto& ch = AddOrGetChannel(clip, kPelvis, "Pelvis");
            ch.Positions =
            {
                { fToSec(0.0f),  { 0.0f, 0.88f,  0.00f } },
                { fToSec(6.0f),  { 0.0f, 0.82f, -0.22f } },
                { fToSec(24.0f), { 0.0f, 0.88f,  0.00f } }
            };
        }
        {
            auto& ch = AddOrGetChannel(clip, kSpine, "Spine");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,   0.0f,  0.0f) },
                { fToSec(6.0f),  EulerDegToQuat(-28.0f,  18.0f, 12.0f) },
                { fToSec(14.0f), EulerDegToQuat(-16.0f,  10.0f,  6.0f) },
                { fToSec(24.0f), EulerDegToQuat(  0.0f,   0.0f,  0.0f) }
            };
        }
        {
            auto& ch = AddOrGetChannel(clip, kHead, "Head");
            ch.Rotations =
            {
                { fToSec(0.0f),  EulerDegToQuat(  0.0f,  0.0f, 0.0f) },
                { fToSec(6.0f),  EulerDegToQuat(-24.0f, -15.0f, 0.0f) },
                { fToSec(24.0f), EulerDegToQuat(  0.0f,  0.0f, 0.0f) }
            };
        }

        return clip;
    }

    std::vector<AnimationClip> ProceduralAnimationLibrary::CreateDefaultHumanoidClips()
    {
        return {
            CreatePlayerSlashClip(),
            CreatePlayerSlash02Clip(),
            CreatePlayerIdleClip(),
            CreatePlayerRunClip(),
            CreateEnemyAttackClip(),
            CreateHitReactClip()
        };
    }

    AnimationClipTimeline ProceduralAnimationLibrary::CreateDefaultSlash02Timeline()
    {
        AnimationClipTimeline timeline{};
        timeline.ClipName = "Player_Slash_02";
        timeline.FrameRate = 60;
        timeline.TotalFrames = 54;

        AnimationNotifyEvent hitBoxEvent{};
        hitBoxEvent.Name = "Slash02_UpperHitBox";
        hitBoxEvent.Type = NotifyTrackType::HitBox;
        hitBoxEvent.StartFrame = 14;
        hitBoxEvent.EndFrame = 28;
        hitBoxEvent.HitBox.BoneName = "RightHand";
        hitBoxEvent.HitBox.LocalOffset = { 0.0f, 0.0f, 0.58f };
        hitBoxEvent.HitBox.Radius = 0.36f;
        hitBoxEvent.HitBox.CapsuleHalfHeight = 0.44f;
        hitBoxEvent.HitBox.DamageMultiplier = 2.1f;
        hitBoxEvent.HitBox.HitStopSeconds = 0.11f;
        timeline.Events.push_back(std::move(hitBoxEvent));

        AnimationNotifyEvent vfxEvent{};
        vfxEvent.Name = "VFX_UpperSlashTrail";
        vfxEvent.Type = NotifyTrackType::VFX;
        vfxEvent.StartFrame = 12;
        vfxEvent.EndFrame = 30;
        vfxEvent.VFX.BoneName = "RightHand";
        vfxEvent.VFX.LocalOffset = { 0.0f, 0.0f, 0.55f };
        vfxEvent.VFX.VFXAssetPath = "Assets/VFX/SlashSpark.json";
        vfxEvent.VFX.EnableWeaponTrail = true;
        vfxEvent.VFX.TrailColor = { 1.0f, 0.58f, 0.18f, 0.82f };
        vfxEvent.VFX.TrailWidthScale = 0.88f;
        vfxEvent.VFX.TrailEmissiveIntensity = 1.65f;
        timeline.Events.push_back(std::move(vfxEvent));

        AnimationNotifyEvent audioEvent{};
        audioEvent.Name = "SE_SlashUpper";
        audioEvent.Type = NotifyTrackType::Audio;
        audioEvent.StartFrame = 11;
        audioEvent.EndFrame = 20;
        audioEvent.Audio.AudioAssetPath = "Assets/Audio/se_slash_upper_02.wav";
        audioEvent.Audio.Volume = 0.95f;
        timeline.Events.push_back(std::move(audioEvent));

        return timeline;
    }

    AnimationClipTimeline ProceduralAnimationLibrary::CreateEnemyAttackTimeline()
    {
        AnimationClipTimeline timeline{};
        timeline.ClipName = "Enemy_Attack_01";
        timeline.FrameRate = 60;
        timeline.TotalFrames = 70;

        AnimationNotifyEvent hitBoxEvent{};
        hitBoxEvent.Name = "Enemy_HeavyCleaveHitBox";
        hitBoxEvent.Type = NotifyTrackType::HitBox;
        hitBoxEvent.StartFrame = 33;
        hitBoxEvent.EndFrame = 46;
        hitBoxEvent.HitBox.BoneName = "RightHand";
        hitBoxEvent.HitBox.LocalOffset = { 0.0f, 0.0f, 0.60f };
        hitBoxEvent.HitBox.Radius = 0.38f;
        hitBoxEvent.HitBox.CapsuleHalfHeight = 0.42f;
        hitBoxEvent.HitBox.DamageMultiplier = 1.0f;
        hitBoxEvent.HitBox.HitStopSeconds = 0.06f;
        timeline.Events.push_back(std::move(hitBoxEvent));

        AnimationNotifyEvent audioEvent{};
        audioEvent.Name = "SE_EnemySwing";
        audioEvent.Type = NotifyTrackType::Audio;
        audioEvent.StartFrame = 30;
        audioEvent.EndFrame = 40;
        audioEvent.Audio.AudioAssetPath = "se_sword_swing";
        audioEvent.Audio.Volume = 0.75f;
        timeline.Events.push_back(std::move(audioEvent));

        return timeline;
    }

    AnimationClipTimeline ProceduralAnimationLibrary::CreateDefaultSlashTimeline()
    {
        AnimationClipTimeline timeline{};
        timeline.ClipName = "Player_Slash_01";
        timeline.FrameRate = 60;
        timeline.TotalFrames = 60;

        AnimationNotifyEvent hitBoxEvent{};
        hitBoxEvent.Name = "Slash_MainHitBox";
        hitBoxEvent.Type = NotifyTrackType::HitBox;
        hitBoxEvent.StartFrame = 16;
        hitBoxEvent.EndFrame = 30;
        hitBoxEvent.HitBox.BoneName = "RightHand";
        hitBoxEvent.HitBox.LocalOffset = { 0.0f, 0.0f, 0.55f };
        hitBoxEvent.HitBox.Radius = 0.32f;
        hitBoxEvent.HitBox.CapsuleHalfHeight = 0.40f;
        hitBoxEvent.HitBox.DamageMultiplier = 1.5f;
        hitBoxEvent.HitBox.HitStopSeconds = 0.08f;
        timeline.Events.push_back(std::move(hitBoxEvent));

        AnimationNotifyEvent vfxEvent{};
        vfxEvent.Name = "VFX_SlashTrail";
        vfxEvent.Type = NotifyTrackType::VFX;
        vfxEvent.StartFrame = 14;
        vfxEvent.EndFrame = 34;
        vfxEvent.VFX.BoneName = "RightHand";
        vfxEvent.VFX.LocalOffset = { 0.0f, 0.0f, 0.50f };
        vfxEvent.VFX.VFXAssetPath = "Assets/VFX/SlashSpark.json";
        vfxEvent.VFX.EnableWeaponTrail = true;
        vfxEvent.VFX.TrailColor = { 0.22f, 0.84f, 1.0f, 0.78f };
        vfxEvent.VFX.TrailWidthScale = 0.78f;
        vfxEvent.VFX.TrailEmissiveIntensity = 1.45f;
        timeline.Events.push_back(std::move(vfxEvent));

        AnimationNotifyEvent audioEvent{};
        audioEvent.Name = "SE_SwordSwing";
        audioEvent.Type = NotifyTrackType::Audio;
        audioEvent.StartFrame = 13;
        audioEvent.EndFrame = 22;
        audioEvent.Audio.AudioAssetPath = "Assets/Audio/se_sword_swing_01.wav";
        audioEvent.Audio.Volume = 0.90f;
        timeline.Events.push_back(std::move(audioEvent));

        return timeline;
    }
} // namespace Engine::Animation
