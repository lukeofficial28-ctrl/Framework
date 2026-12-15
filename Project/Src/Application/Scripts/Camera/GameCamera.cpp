#include "Application/Scripts/Camera/GameCamera.h"
#include "Engine/Physics/CollisionSystem.h"

#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game
{
    namespace
    {
        System::Math::Vector3 Lerp3(const System::Math::Vector3& a, const System::Math::Vector3& b, Engine::f32 t) noexcept
        {
            return {
                a.X + (b.X - a.X) * t,
                a.Y + (b.Y - a.Y) * t,
                a.Z + (b.Z - a.Z) * t
            };
        }
    } // namespace

    void GameCamera::BindConfig(const Engine::Serialization::CameraConfig* config) noexcept
    {
        m_config = config;
        if (m_config)
        {
            BaseFOVDegrees = m_config->BaseFovDeg;
            TargetDistance = m_config->TargetDistance;
            PivotHeight = m_config->PivotHeight;
            ShoulderOffset = m_config->ShoulderOffset;
            SensitivityX = m_config->SensitivityX;
            SensitivityY = m_config->SensitivityY;
            m_ultBlendOutDuration = m_config->UltBlendOutDurationSec;
        }
    }

    Engine::f32 GameCamera::SmoothStep(Engine::f32 x) noexcept
    {
        const Engine::f32 t = std::clamp(x, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    Engine::f32 GameCamera::SmootherStep(Engine::f32 x) noexcept
    {
        const Engine::f32 t = std::clamp(x, 0.0f, 1.0f);
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }

    Engine::f32 GameCamera::WrapAngleRad(Engine::f32 angle) noexcept
    {
        constexpr Engine::f32 kPi = std::numbers::pi_v<Engine::f32>;
        constexpr Engine::f32 kTwoPi = 2.0f * kPi;
        while (angle > kPi)  angle -= kTwoPi;
        while (angle < -kPi) angle += kTwoPi;
        return angle;
    }

    void GameCamera::Reset(const System::Math::Vector3& playerPos, Engine::f32 playerYawRad)
    {
        const auto& cfg = GetConfig();
        m_yawRad = playerYawRad;
        m_pitchRad = cfg.DefaultPitchRad;
        m_currentDistance = TargetDistance;
        m_actualDistance = TargetDistance;
        m_collisionDistVelocity = 0.0f;
        m_currentFOV = BaseFOVDegrees;
        m_currentPivot = { playerPos.X, playerPos.Y + PivotHeight, playerPos.Z };
        m_pivotInitialized = true;
        m_lockOnBlend = 0.0f;
        m_lockOnFrameDistAdd = 0.0f;
        m_hasSmoothedLockTargetPos = false;

        m_isUltActive = false;
        m_ultTimer = 0.0f;
        m_ultBlendOutTimer = 0.0f;
        m_ultBlendOutDuration = cfg.UltBlendOutDurationSec;
        m_isIntroActive = false;
        m_introElapsed = 0.0f;
        m_isCinematicOrbit = false;
    }

    void GameCamera::TriggerUltMode(
        Engine::f32 durationSec,
        const System::Math::Vector3& startPos,
        const System::Math::Vector3& forwardDir,
        const Engine::Rendering::SceneCamera& currentCam)
    {
        const auto& cfg = GetConfig();
        m_ultDuration = std::max(0.8f, durationSec);
        m_ultTimer = m_ultDuration;
        m_ultBlendOutDuration = cfg.UltBlendOutDurationSec;
        m_isUltActive = true;
        m_ultBlendOutTimer = 0.0f;
        m_isIntroActive = false;

        System::Math::Vector3 fwd = { forwardDir.X, 0.0f, forwardDir.Z };
        const Engine::f32 fwdLen = std::sqrt(fwd.X * fwd.X + fwd.Z * fwd.Z);
        if (fwdLen > 1e-4f) { fwd.X /= fwdLen; fwd.Z /= fwdLen; }
        else { fwd = { 0.0f, 0.0f, 1.0f }; }

        const System::Math::Vector3 right{ fwd.Z, 0.0f, -fwd.X };

        m_ultPassEye = {
            startPos.X + fwd.X * cfg.UltPassForwardDist - right.X * cfg.UltPassLeftOffset,
            startPos.Y + cfg.UltPassEyeHeight,
            startPos.Z + fwd.Z * cfg.UltPassForwardDist - right.Z * cfg.UltPassLeftOffset
        };
        m_ultPassFocus = {
            startPos.X + fwd.X * cfg.UltPassFocusForwardDist,
            startPos.Y + cfg.UltPassFocusHeight,
            startPos.Z + fwd.Z * cfg.UltPassFocusForwardDist
        };

        m_ultFinishEye = {
            startPos.X + fwd.X * cfg.UltFinishForwardDist - right.X * cfg.UltFinishLeftOffset,
            startPos.Y + cfg.UltFinishEyeHeight,
            startPos.Z + fwd.Z * cfg.UltFinishForwardDist - right.Z * cfg.UltFinishLeftOffset
        };
        m_ultFinishFocus = {
            startPos.X + fwd.X * cfg.UltFinishFocusForwardDist,
            startPos.Y + cfg.UltFinishFocusHeight,
            startPos.Z + fwd.Z * cfg.UltFinishFocusForwardDist
        };

        m_ultStartCamEye = currentCam.Position;
        m_ultStartCamFocus = { m_currentPivot.X, m_currentPivot.Y + 0.20f, m_currentPivot.Z };
        m_ultEye = m_ultStartCamEye;
        m_ultFocus = m_ultStartCamFocus;
    }

    void GameCamera::TriggerStandUpIntroMode(
        const System::Math::Vector3& playerPos,
        const System::Math::Vector3& playerForward,
        Engine::f32 holdDurationSec,
        Engine::f32 transitionDurationSec)
    {
        m_isIntroActive = true;
        m_introElapsed = 0.0f;
        m_introHoldDuration = std::max(0.15f, holdDurationSec);
        m_introTransitionDuration = std::max(0.25f, transitionDurationSec);
        m_introPlayerPos = playerPos;

        System::Math::Vector3 fwd{ playerForward.X, 0.0f, playerForward.Z };
        const Engine::f32 len = std::sqrt(fwd.X * fwd.X + fwd.Z * fwd.Z);
        if (len > 1e-4f) { fwd.X /= len; fwd.Z /= len; }
        else { fwd = { 0.0f, 0.0f, 1.0f }; }
        m_introForward = fwd;
        m_introRight = { fwd.Z, 0.0f, -fwd.X };

        m_currentPivot = { playerPos.X, playerPos.Y + PivotHeight, playerPos.Z };
        m_pivotInitialized = true;
        m_lockOnBlend = 0.0f;
        m_lockOnFrameDistAdd = 0.0f;
        m_hasSmoothedLockTargetPos = false;
        m_currentDistance = TargetDistance;
        m_actualDistance = TargetDistance;
        m_collisionDistVelocity = 0.0f;
        m_currentFOV = GetConfig().IntroHeroFovDeg;
    }

    void GameCamera::TriggerCinematicOrbit(
        const System::Math::Vector3& centerPos,
        Engine::f32 distance,
        Engine::f32 pitchDeg,
        Engine::f32 orbitSpeedDegPerSec) noexcept
    {
        m_isCinematicOrbit = true;
        m_isIntroActive = false;
        m_isUltActive = false;
        m_orbitCenter = centerPos;
        m_orbitDistance = std::max(4.0f, distance);
        m_orbitActualDistance = m_orbitDistance;
        m_orbitDistVelocity = 0.0f;
        m_orbitPitchRad = DirectX::XMConvertToRadians(std::clamp(pitchDeg, 4.0f, 45.0f));
        m_orbitSpeedRad = DirectX::XMConvertToRadians(orbitSpeedDegPerSec);
    }

    namespace
    {
        Engine::f32 SmoothDampScalar(
            Engine::f32 current,
            Engine::f32 target,
            Engine::f32& velocity,
            Engine::f32 smoothTime,
            Engine::f32 dt) noexcept
        {
            const Engine::f32 omega = 2.0f / std::max(0.001f, smoothTime);
            const Engine::f32 x = omega * dt;
            const Engine::f32 expVal = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
            const Engine::f32 change = current - target;
            const Engine::f32 temp = (velocity + omega * change) * dt;
            velocity = (velocity - omega * temp) * expVal;
            return target + (change + temp) * expVal;
        }
    } // namespace

    void GameCamera::UpdateCinematicOrbitMode(
        Engine::f32 udt,
        const Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& outCamera,
        Engine::Rendering::MeshLibrary* meshLibrary)
    {
        const auto& cfg = GetConfig();
        m_yawRad = WrapAngleRad(m_yawRad + m_orbitSpeedRad * udt);
        const Engine::f32 fovT = std::min(1.0f, udt * 4.0f);
        m_currentFOV += (cfg.CinematicTelephotoFovDeg - m_currentFOV) * fovT;
        outCamera.FOVDegrees = m_currentFOV;

        const System::Math::Vector3 focus{ m_orbitCenter.X, m_orbitCenter.Y + 0.15f, m_orbitCenter.Z };
        const System::Math::Vector3 orbitDir{
            -std::sin(m_yawRad) * std::cos(m_orbitPitchRad),
            std::sin(m_orbitPitchRad),
            -std::cos(m_yawRad) * std::cos(m_orbitPitchRad)
        };
        const System::Math::Vector3 rawEye{
            focus.X + orbitDir.X * m_orbitDistance,
            focus.Y + orbitDir.Y * m_orbitDistance,
            focus.Z + orbitDir.Z * m_orbitDistance
        };
        const System::Math::Vector3 clippedEye =
            PhysicsCollisionSystem::ClipCameraSpringArm(world, focus, rawEye, 0.65f, 3.6f, meshLibrary);
        const Engine::f32 targetOrbitDist = std::clamp(
            std::sqrt(
                (clippedEye.X - focus.X) * (clippedEye.X - focus.X) +
                (clippedEye.Y - focus.Y) * (clippedEye.Y - focus.Y) +
                (clippedEye.Z - focus.Z) * (clippedEye.Z - focus.Z)),
            3.6f,
            m_orbitDistance);

        const Engine::f32 smoothT = (targetOrbitDist < m_orbitActualDistance) ? cfg.CollisionSmoothIn : cfg.CollisionSmoothOut;
        m_orbitActualDistance = SmoothDampScalar(m_orbitActualDistance, targetOrbitDist, m_orbitDistVelocity, smoothT, udt);

        const System::Math::Vector3 eye{
            focus.X + orbitDir.X * m_orbitActualDistance,
            focus.Y + orbitDir.Y * m_orbitActualDistance,
            focus.Z + orbitDir.Z * m_orbitActualDistance
        };
        outCamera.LookAt(eye, focus);
    }

    void GameCamera::UpdateLockOnAndOrbitInput(
        const System::Platform::InputDevice& input,
        Engine::f32 udt,
        bool allowOrbitDrag,
        bool allowZoom,
        const System::Math::Vector3& playerPos,
        const Engine::Scene::EntityRecord* lockedTarget,
        bool hasValidLockTarget)
    {
        const auto& cfg = GetConfig();
        const Engine::f32 targetLockBlend = hasValidLockTarget ? 1.0f : 0.0f;
        m_lockOnBlend += (targetLockBlend - m_lockOnBlend) * std::min(1.0f, udt * cfg.LockOnBlendSpeed);

        if (hasValidLockTarget)
        {
            const System::Math::Vector3 desiredLockPos = lockedTarget->Combat.WeakPointActive
                ? lockedTarget->Combat.WeakPointPosition
                : System::Math::Vector3{
                    lockedTarget->Transform.Position.X,
                    lockedTarget->Transform.Position.Y + 1.15f,
                    lockedTarget->Transform.Position.Z
                };
            if (!m_hasSmoothedLockTargetPos)
            {
                m_smoothedLockTargetPos = desiredLockPos;
                m_hasSmoothedLockTargetPos = true;
            }
            else
            {
                const Engine::f32 lockLerp = std::min(1.0f, udt * 14.0f);
                m_smoothedLockTargetPos.X += (desiredLockPos.X - m_smoothedLockTargetPos.X) * lockLerp;
                m_smoothedLockTargetPos.Y += (desiredLockPos.Y - m_smoothedLockTargetPos.Y) * lockLerp;
                m_smoothedLockTargetPos.Z += (desiredLockPos.Z - m_smoothedLockTargetPos.Z) * lockLerp;
            }
        }
        else
        {
            m_hasSmoothedLockTargetPos = false;
        }

        if (!m_isUltActive && !m_isIntroActive)
        {
            if (hasValidLockTarget)
            {
                const Engine::f32 dx = m_smoothedLockTargetPos.X - playerPos.X;
                const Engine::f32 dy = m_smoothedLockTargetPos.Y - (playerPos.Y + PivotHeight);
                const Engine::f32 dz = m_smoothedLockTargetPos.Z - playerPos.Z;
                const Engine::f32 horizDist = std::hypot(dx, dz);
                if (horizDist > 0.25f)
                {
                    const Engine::f32 desiredYaw = std::atan2(dx, dz);
                    const Engine::f32 diffYaw = WrapAngleRad(desiredYaw - m_yawRad);
                    m_yawRad = WrapAngleRad(m_yawRad + diffYaw * std::min(1.0f, udt * 10.5f));

                    const Engine::f32 elevRad = std::atan2(dy, horizDist);
                    const Engine::f32 closeLift = std::clamp(1.0f - horizDist / 4.8f, 0.0f, 1.0f) * 0.11f;
                    const Engine::f32 desiredPitch = std::clamp(cfg.LockOnBasePitchRad + closeLift - elevRad * 0.55f, -0.18f, 0.72f);
                    m_pitchRad += (desiredPitch - m_pitchRad) * std::min(1.0f, udt * 8.0f);
                }
            }
            else if (allowOrbitDrag && (input.IsCursorLocked() || input.IsMouseDown(System::Platform::MouseButton::Right)))
            {
                const Engine::f32 sx = InvertX ? -1.0f : 1.0f;
                const Engine::f32 sy = InvertY ? -1.0f : 1.0f;
                m_yawRad = WrapAngleRad(m_yawRad + input.GetMouseDeltaX() * SensitivityX * sx);
                m_pitchRad = std::clamp(m_pitchRad + input.GetMouseDeltaY() * SensitivityY * sy, -0.35f, 1.12f);
            }

            if (allowZoom && !hasValidLockTarget && std::abs(input.GetWheelDelta()) > 0.001f &&
                !input.IsMouseDown(System::Platform::MouseButton::Middle) &&
                !input.IsMouseTriggered(System::Platform::MouseButton::Middle))
            {
                TargetDistance = std::clamp(TargetDistance - input.GetWheelDelta() * 0.45f, 2.2f, 10.5f);
            }
        }

        m_currentDistance += (TargetDistance - m_currentDistance) * std::min(1.0f, udt * 10.0f);

        const System::Math::Vector3 targetPivot{ playerPos.X, playerPos.Y + PivotHeight, playerPos.Z };
        if (!m_pivotInitialized)
        {
            m_currentPivot = targetPivot;
            m_pivotInitialized = true;
        }
        else
        {
            const Engine::f32 horizT = std::min(1.0f, udt * cfg.HorizontalFollowSpeed);
            const Engine::f32 vertT = std::min(1.0f, udt * cfg.VerticalFollowSpeed);
            m_currentPivot.X += (targetPivot.X - m_currentPivot.X) * horizT;
            m_currentPivot.Z += (targetPivot.Z - m_currentPivot.Z) * horizT;
            m_currentPivot.Y += (targetPivot.Y - m_currentPivot.Y) * vertT;
        }
    }

    void GameCamera::UpdateDynamicFov(
        Engine::f32 udt,
        bool isDashing,
        Engine::Rendering::SceneCamera& outCamera)
    {
        const auto& cfg = GetConfig();
        Engine::f32 targetFOV = BaseFOVDegrees;
        if (m_isUltActive)
        {
            targetFOV = cfg.CinematicTelephotoFovDeg;
        }
        else if (m_isIntroActive)
        {
            if (m_introElapsed < m_introHoldDuration)
            {
                targetFOV = cfg.IntroHeroFovDeg;
            }
            else
            {
                const Engine::f32 u = (m_introElapsed - m_introHoldDuration) / std::max(0.01f, m_introTransitionDuration);
                targetFOV = cfg.IntroHeroFovDeg + (BaseFOVDegrees - cfg.IntroHeroFovDeg) * SmootherStep(u);
            }
        }
        else if (EnableDynamicFOV && isDashing)
        {
            targetFOV = BaseFOVDegrees + cfg.DashFovAdd;
        }

        const Engine::f32 fovSpeed = m_isUltActive ? 12.0f : 8.0f;
        m_currentFOV += (targetFOV - m_currentFOV) * std::min(1.0f, udt * fovSpeed);

        Engine::f32 fovKickOffset = 0.0f;
        if (m_fovKickTimer > 0.0f)
        {
            m_fovKickTimer = std::max(0.0f, m_fovKickTimer - udt);
            const Engine::f32 frac = std::clamp(m_fovKickTimer / std::max(0.01f, m_fovKickDuration), 0.0f, 1.0f);
            fovKickOffset = m_fovKickTarget * std::sin(frac * 3.14159265f * 0.5f);
            if (m_fovKickTimer <= 0.0f) m_fovKickTarget = 0.0f;
        }
        outCamera.FOVDegrees = std::clamp(m_currentFOV + (EnableDynamicFOV ? fovKickOffset : 0.0f), 32.0f, 92.0f);
    }

    void GameCamera::ComputeNormalTpsPose(
        Engine::f32 udt,
        bool isDashing,
        const System::Math::Vector3& playerPos,
        const Engine::Scene::EntityRecord* lockedTarget,
        bool hasValidLockTarget,
        const Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary* meshLibrary,
        System::Math::Vector3& outEye,
        System::Math::Vector3& outFocus)
    {
        const auto& cfg = GetConfig();
        Engine::f32 targetFrameDistAdd = 0.0f;
        if (hasValidLockTarget)
        {
            const Engine::f32 hDist = std::hypot(
                m_smoothedLockTargetPos.X - playerPos.X,
                m_smoothedLockTargetPos.Z - playerPos.Z);
            if (lockedTarget->Combat.IsBoss)
            {
                targetFrameDistAdd += lockedTarget->EnemyAI.HoverStationary ? 1.55f : 0.95f;
            }
            if (hDist < 3.8f)
            {
                targetFrameDistAdd += std::clamp((3.8f - hDist) / 3.8f, 0.0f, 1.0f) * 0.55f;
            }
        }
        m_lockOnFrameDistAdd += (targetFrameDistAdd - m_lockOnFrameDistAdd) * std::min(1.0f, udt * 5.0f);

        const Engine::f32 desiredDist =
            m_currentDistance +
            (isDashing ? cfg.DashDistanceAdd : 0.0f) +
            (cfg.LockOnDistanceAdd * m_lockOnBlend) +
            m_lockOnFrameDistAdd;
        const Engine::f32 desiredShoulder = ShoulderOffset + (cfg.LockOnShoulderAdd * m_lockOnBlend);

        const Engine::f32 sinY = std::sin(m_yawRad);
        const Engine::f32 cosY = std::cos(m_yawRad);
        const Engine::f32 sinP = std::sin(m_pitchRad);
        const Engine::f32 cosP = std::cos(m_pitchRad);

        const System::Math::Vector3 orbitBack{ -sinY * cosP, sinP, -cosY * cosP };
        const System::Math::Vector3 camRight{ cosY, 0.0f, -sinY };
        const System::Math::Vector3 raisedPivot{
            m_currentPivot.X,
            m_currentPivot.Y + cfg.LockOnPivotLiftY * m_lockOnBlend,
            m_currentPivot.Z
        };

        const System::Math::Vector3 rawCamPos{
            raisedPivot.X + orbitBack.X * desiredDist + camRight.X * desiredShoulder,
            raisedPivot.Y + orbitBack.Y * desiredDist,
            raisedPivot.Z + orbitBack.Z * desiredDist + camRight.Z * desiredShoulder
        };
        const System::Math::Vector3 clippedPos =
            PhysicsCollisionSystem::ClipCameraSpringArm(world, raisedPivot, rawCamPos, cfg.WallMargin, cfg.MinArmLength, meshLibrary);

        const Engine::f32 rawOffsetLen = std::sqrt(
            (rawCamPos.X - raisedPivot.X) * (rawCamPos.X - raisedPivot.X) +
            (rawCamPos.Y - raisedPivot.Y) * (rawCamPos.Y - raisedPivot.Y) +
            (rawCamPos.Z - raisedPivot.Z) * (rawCamPos.Z - raisedPivot.Z));
        const Engine::f32 clippedDist = std::sqrt(
            (clippedPos.X - raisedPivot.X) * (clippedPos.X - raisedPivot.X) +
            (clippedPos.Y - raisedPivot.Y) * (clippedPos.Y - raisedPivot.Y) +
            (clippedPos.Z - raisedPivot.Z) * (clippedPos.Z - raisedPivot.Z));
        const Engine::f32 targetAllowedDist = std::clamp(clippedDist, cfg.MinArmLength, std::max(cfg.MinArmLength, rawOffsetLen));

        const Engine::f32 smoothTime = (targetAllowedDist < m_actualDistance) ? cfg.CollisionSmoothIn : cfg.CollisionSmoothOut;
        m_actualDistance = SmoothDampScalar(m_actualDistance, targetAllowedDist, m_collisionDistVelocity, smoothTime, udt);

        const Engine::f32 occlusionRatio = std::clamp(m_actualDistance / std::max(0.1f, rawOffsetLen), 0.0f, 1.0f);
        const Engine::f32 closeProximity = 1.0f - occlusionRatio;
        const Engine::f32 smartLiftY = cfg.CollisionLiftAmount * closeProximity;

        const Engine::f32 effDist = desiredDist * occlusionRatio;
        const Engine::f32 effShoulder = desiredShoulder * occlusionRatio;
        const System::Math::Vector3 effectivePivot{ raisedPivot.X, raisedPivot.Y + smartLiftY, raisedPivot.Z };
        outEye = {
            effectivePivot.X + orbitBack.X * effDist + camRight.X * effShoulder,
            effectivePivot.Y + orbitBack.Y * effDist,
            effectivePivot.Z + orbitBack.Z * effDist + camRight.Z * effShoulder
        };
        outFocus = {
            effectivePivot.X + camRight.X * (effShoulder * 0.22f),
            effectivePivot.Y - 0.12f * m_lockOnBlend,
            effectivePivot.Z + camRight.Z * (effShoulder * 0.22f)
        };

        if (hasValidLockTarget)
        {
            const System::Math::Vector3 eFocus = m_smoothedLockTargetPos;
            const Engine::f32 tx = eFocus.X - outFocus.X;
            const Engine::f32 ty = eFocus.Y - outFocus.Y;
            const Engine::f32 tz = eFocus.Z - outFocus.Z;
            const Engine::f32 d = std::sqrt(tx * tx + ty * ty + tz * tz);
            if (d > 0.01f)
            {
                const Engine::f32 pull = std::min(d * cfg.LockOnFocusPullRatio, cfg.LockOnFocusPullMax);
                outFocus.X += (tx / d) * pull;
                outFocus.Y += (ty / d) * pull;
                outFocus.Z += (tz / d) * pull;
            }
        }
    }

    void GameCamera::ApplyCinematicOverrides(
        const System::Math::Vector3& playerPos,
        const Engine::Scene::World& world,
        Engine::Rendering::MeshLibrary* meshLibrary,
        const System::Math::Vector3& normalEye,
        const System::Math::Vector3& normalFocus,
        System::Math::Vector3& inOutEye,
        System::Math::Vector3& inOutFocus)
    {
        const auto& cfg = GetConfig();

        if (m_isIntroActive && !m_isUltActive)
        {
            const Engine::f32 holdSmooth = SmoothStep(m_introElapsed / std::max(0.01f, m_introHoldDuration));
            const Engine::f32 frontDist  = cfg.IntroFrontDistStart   + (cfg.IntroFrontDistEnd   - cfg.IntroFrontDistStart)   * holdSmooth;
            const Engine::f32 sideOff    = cfg.IntroSideOffsetStart  + (cfg.IntroSideOffsetEnd  - cfg.IntroSideOffsetStart)  * holdSmooth;
            const Engine::f32 camH       = cfg.IntroCamHeightStart   + (cfg.IntroCamHeightEnd   - cfg.IntroCamHeightStart)   * holdSmooth;
            const Engine::f32 focusH     = cfg.IntroFocusHeightStart + (cfg.IntroFocusHeightEnd - cfg.IntroFocusHeightStart) * holdSmooth;

            const System::Math::Vector3 introEye{
                playerPos.X + m_introForward.X * frontDist + m_introRight.X * sideOff,
                playerPos.Y + camH,
                playerPos.Z + m_introForward.Z * frontDist + m_introRight.Z * sideOff
            };
            const System::Math::Vector3 introFocus{ playerPos.X, playerPos.Y + focusH, playerPos.Z };

            if (m_introElapsed < m_introHoldDuration)
            {
                inOutEye = introEye;
                inOutFocus = introFocus;
            }
            else
            {
                const Engine::f32 s = SmootherStep((m_introElapsed - m_introHoldDuration) / std::max(0.01f, m_introTransitionDuration));
                const System::Math::Vector3 blendedFocus = Lerp3(introFocus, normalFocus, s);

                const System::Math::Vector3 sv{ introEye.X - introFocus.X, introEye.Y - introFocus.Y, introEye.Z - introFocus.Z };
                const System::Math::Vector3 ev{ normalEye.X - normalFocus.X, normalEye.Y - normalFocus.Y, normalEye.Z - normalFocus.Z };
                const Engine::f32 sDist = std::hypot(sv.X, sv.Z);
                const Engine::f32 eDist = std::hypot(ev.X, ev.Z);
                const Engine::f32 sAng = std::atan2(sv.X, sv.Z);
                const Engine::f32 eAng = std::atan2(ev.X, ev.Z);
                const Engine::f32 dAng = WrapAngleRad(eAng - sAng);
                const Engine::f32 curAng = sAng + dAng * s;
                const Engine::f32 curDist = sDist + (eDist - sDist) * s;
                const Engine::f32 curY = sv.Y + (ev.Y - sv.Y) * s;

                inOutEye = {
                    blendedFocus.X + std::sin(curAng) * curDist,
                    blendedFocus.Y + curY,
                    blendedFocus.Z + std::cos(curAng) * curDist
                };
                inOutFocus = blendedFocus;
            }
            inOutEye = PhysicsCollisionSystem::ClipCameraSpringArm(
                world, inOutFocus, inOutEye, cfg.WallMargin, cfg.MinArmLength, meshLibrary);
        }
        else if (m_isUltActive)
        {
            const Engine::f32 elapsed = m_ultDuration - m_ultTimer;
            if (elapsed < cfg.UltPhaseInEndSec)
            {
                const Engine::f32 b = SmoothStep(elapsed / std::max(0.01f, cfg.UltPhaseInEndSec));
                m_ultEye = Lerp3(m_ultStartCamEye, m_ultPassEye, b);
                m_ultFocus = Lerp3(m_ultStartCamFocus, m_ultPassFocus, b);
            }
            else if (elapsed < cfg.UltPhasePassEndSec)
            {
                m_ultEye = m_ultPassEye;
                m_ultFocus = m_ultPassFocus;
            }
            else if (elapsed < cfg.UltPhasePanEndSec)
            {
                const Engine::f32 b = SmoothStep((elapsed - cfg.UltPhasePassEndSec) / std::max(0.05f, cfg.UltPhasePanEndSec - cfg.UltPhasePassEndSec));
                m_ultEye = Lerp3(m_ultPassEye, m_ultFinishEye, b);
                m_ultFocus = Lerp3(m_ultPassFocus, m_ultFinishFocus, b);
            }
            else
            {
                m_ultEye = m_ultFinishEye;
                m_ultFocus = m_ultFinishFocus;
            }

            m_ultEye = PhysicsCollisionSystem::ClipCameraSpringArm(
                world, m_ultFocus, m_ultEye, cfg.WallMargin, cfg.MinArmLength, meshLibrary);
            inOutEye = m_ultEye;
            inOutFocus = m_ultFocus;
        }
        else if (m_ultBlendOutTimer > 0.0f)
        {
            const Engine::f32 s = SmoothStep(m_ultBlendOutTimer / std::max(0.05f, m_ultBlendOutDuration));
            inOutEye = Lerp3(normalEye, m_ultBlendStartEye, s);
            inOutFocus = Lerp3(normalFocus, m_ultBlendStartFocus, s);
            inOutEye = PhysicsCollisionSystem::ClipCameraSpringArm(
                world, inOutFocus, inOutEye, cfg.WallMargin, cfg.MinArmLength, meshLibrary);
        }
    }

    void GameCamera::Update(
        const System::Platform::InputDevice& input,
        Engine::f32 simDt,
        Engine::f32 unscaledDt,
        bool allowOrbitDrag,
        bool allowZoom,
        bool isDashing,
        const System::Math::Vector3& playerPos,
        const Engine::Scene::EntityRecord* lockedTarget,
        const Engine::Scene::World& world,
        Engine::Rendering::SceneCamera& outCamera,
        Engine::Rendering::MeshLibrary* meshLibrary)
    {
        (void)simDt;
        const Engine::f32 udt = std::min(std::max(unscaledDt, 0.0f), 0.1f);

        if (m_isCinematicOrbit)
        {
            UpdateCinematicOrbitMode(udt, world, outCamera, meshLibrary);
            return;
        }

        if (m_isIntroActive)
        {
            m_introElapsed += udt;
            if (m_introElapsed >= (m_introHoldDuration + m_introTransitionDuration))
            {
                m_isIntroActive = false;
            }
        }
        if (m_isUltActive)
        {
            m_ultTimer -= udt;
            if (m_ultTimer <= 0.0f)
            {
                m_isUltActive = false;
                m_ultBlendOutTimer = m_ultBlendOutDuration;
                m_ultBlendStartEye = m_ultEye;
                m_ultBlendStartFocus = m_ultFocus;
            }
        }
        else if (m_ultBlendOutTimer > 0.0f)
        {
            m_ultBlendOutTimer = std::max(0.0f, m_ultBlendOutTimer - udt);
        }

        const bool hasValidLockTarget = (lockedTarget && lockedTarget->Active && !lockedTarget->Combat.IsDead);
        UpdateLockOnAndOrbitInput(input, udt, allowOrbitDrag, allowZoom, playerPos, lockedTarget, hasValidLockTarget);
        UpdateDynamicFov(udt, isDashing, outCamera);

        System::Math::Vector3 normalEye{};
        System::Math::Vector3 normalFocus{};
        ComputeNormalTpsPose(udt, isDashing, playerPos, lockedTarget, hasValidLockTarget, world, meshLibrary, normalEye, normalFocus);

        System::Math::Vector3 finalEye = normalEye;
        System::Math::Vector3 finalFocus = normalFocus;
        ApplyCinematicOverrides(playerPos, world, meshLibrary, normalEye, normalFocus, finalEye, finalFocus);

        outCamera.LookAt(finalEye, finalFocus);
    }
} // namespace Game
