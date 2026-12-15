#pragma once

#include "System/Core/Math.h"
#include "System/Core/CoreTypes.h"
#include "Engine/Rendering/MeshLibrary.h"
#include "Engine/Rendering/SceneCamera.h"
#include "System/Platform/InputDevice.h"
#include "Engine/Scene/World.h"
#include "Engine/Data/GameConfigManager.h"

namespace Game
{
    // Ported faithfully from E:\FrameworkDx12 GameCamera:
    // - 2-axis damped TPS follow camera (horizontal snappy + vertical shock absorption)
    // - Shoulder offset + Dynamic Dash FOV/Distance
    // - Lock-On smooth tracking & focus pull framing
    // - SmoothDamp wall occlusion + Smart Lift
    // - 3-stage ULT cinematic telephoto low-angle camera
    // - Stand-Up Intro hero arc camera
    // - Stage Clear cinematic orbit camera
    class GameCamera final
    {
    public:
        void BindConfig(const Engine::Serialization::CameraConfig* config) noexcept;
        [[nodiscard]] const Engine::Serialization::CameraConfig& GetConfig() const noexcept
        {
            static const Engine::Serialization::CameraConfig kDefault{};
            return m_config ? *m_config : kDefault;
        }

        void Reset(const System::Math::Vector3& playerPos, Engine::f32 playerYawRad);

        void TriggerUltMode(
            Engine::f32 durationSec,
            const System::Math::Vector3& startPos,
            const System::Math::Vector3& forwardDir,
            const Engine::Rendering::SceneCamera& currentCam);

        void TriggerStandUpIntroMode(
            const System::Math::Vector3& playerPos,
            const System::Math::Vector3& playerForward,
            Engine::f32 holdDurationSec = 0.85f,
            Engine::f32 transitionDurationSec = 0.95f);

        void StopIntroMode() noexcept { m_isIntroActive = false; }

        void TriggerCinematicOrbit(
            const System::Math::Vector3& centerPos,
            Engine::f32 distance = 13.5f,
            Engine::f32 pitchDeg = 14.0f,
            Engine::f32 orbitSpeedDegPerSec = 22.0f) noexcept;
        void StopCinematicOrbit() noexcept { m_isCinematicOrbit = false; }

        // Momentary kinetic FOV punch (negative = zoom-in punch on heavy hit / counter, positive = speed burst)
        void TriggerFovKick(Engine::f32 deltaDegrees, Engine::f32 durationSec = 0.16f) noexcept
        {
            if (std::abs(deltaDegrees) >= std::abs(m_fovKickTarget) || m_fovKickTimer <= 0.0f)
            {
                m_fovKickTarget = deltaDegrees;
            }
            m_fovKickDuration = std::max(durationSec, 0.05f);
            m_fovKickTimer = std::max(m_fovKickTimer, m_fovKickDuration);
        }

        void Update(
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
            Engine::Rendering::MeshLibrary* meshLibrary = nullptr);

        [[nodiscard]] Engine::f32 GetYawRadians() const noexcept { return m_yawRad; }
        [[nodiscard]] Engine::f32 GetPitchRadians() const noexcept { return m_pitchRad; }
        [[nodiscard]] bool IsUltCameraActive() const noexcept { return m_isUltActive || m_ultBlendOutTimer > 0.0f; }
        [[nodiscard]] bool IsIntroActive() const noexcept { return m_isIntroActive; }
        [[nodiscard]] bool IsCinematicOrbitActive() const noexcept { return m_isCinematicOrbit; }

        // User-tunable settings (wired to Pause / Settings Menu)
        Engine::f32 SensitivityX = 0.0024f;
        Engine::f32 SensitivityY = 0.0020f;
        bool InvertX = false;
        bool InvertY = false;
        Engine::f32 BaseFOVDegrees = 60.0f;
        Engine::f32 TargetDistance = 4.8f;
        Engine::f32 PivotHeight = 1.35f;
        Engine::f32 ShoulderOffset = 0.65f;
        bool EnableDynamicFOV = true;

    private:
        static Engine::f32 SmoothStep(Engine::f32 x) noexcept;
        static Engine::f32 SmootherStep(Engine::f32 x) noexcept;
        static Engine::f32 WrapAngleRad(Engine::f32 angle) noexcept;

        // Orbit & Follow state
        Engine::f32 m_yawRad = 0.0f;
        Engine::f32 m_pitchRad = 0.24f;
        Engine::f32 m_currentDistance = 4.8f;
        Engine::f32 m_actualDistance = 4.8f;
        Engine::f32 m_collisionDistVelocity = 0.0f;
        Engine::f32 m_currentFOV = 60.0f;
        Engine::f32 m_fovKickTarget = 0.0f;
        Engine::f32 m_fovKickTimer = 0.0f;
        Engine::f32 m_fovKickDuration = 0.16f;
        System::Math::Vector3 m_currentPivot{ 0.0f, 1.35f, 0.0f };
        bool m_pivotInitialized = false;
        Engine::f32 m_lockOnBlend = 0.0f;
        Engine::f32 m_lockOnFrameDistAdd = 0.0f;
        System::Math::Vector3 m_smoothedLockTargetPos{ 0.0f, 0.0f, 0.0f };
        bool m_hasSmoothedLockTargetPos = false;

        // ULT 3-stage cinematic camera state
        bool m_isUltActive = false;
        Engine::f32 m_ultDuration = 1.85f;
        Engine::f32 m_ultTimer = 0.0f;
        Engine::f32 m_ultBlendOutDuration = 0.42f;
        Engine::f32 m_ultBlendOutTimer = 0.0f;
        System::Math::Vector3 m_ultStartCamEye{};
        System::Math::Vector3 m_ultStartCamFocus{};
        System::Math::Vector3 m_ultPassEye{};
        System::Math::Vector3 m_ultPassFocus{};
        System::Math::Vector3 m_ultFinishEye{};
        System::Math::Vector3 m_ultFinishFocus{};
        System::Math::Vector3 m_ultEye{};
        System::Math::Vector3 m_ultFocus{};
        System::Math::Vector3 m_ultBlendStartEye{};
        System::Math::Vector3 m_ultBlendStartFocus{};

        // Stand-Up Intro hero camera state
        bool m_isIntroActive = false;
        Engine::f32 m_introElapsed = 0.0f;
        Engine::f32 m_introHoldDuration = 0.85f;
        Engine::f32 m_introTransitionDuration = 0.95f;
        System::Math::Vector3 m_introPlayerPos{};
        System::Math::Vector3 m_introForward{ 0.0f, 0.0f, 1.0f };
        System::Math::Vector3 m_introRight{ 1.0f, 0.0f, 0.0f };

        // Clear Cinematic Orbit state
        bool m_isCinematicOrbit = false;
        System::Math::Vector3 m_orbitCenter{};
        const Engine::Serialization::CameraConfig* m_config = nullptr;
        Engine::f32 m_orbitDistance = 13.5f;
        Engine::f32 m_orbitActualDistance = 13.5f;
        Engine::f32 m_orbitDistVelocity = 0.0f;
        Engine::f32 m_orbitPitchRad = 0.24f;
        Engine::f32 m_orbitSpeedRad = 0.38f;

        void UpdateCinematicOrbitMode(
            Engine::f32 udt,
            const Engine::Scene::World& world,
            Engine::Rendering::SceneCamera& outCamera,
            Engine::Rendering::MeshLibrary* meshLibrary);
        void UpdateLockOnAndOrbitInput(
            const System::Platform::InputDevice& input,
            Engine::f32 udt,
            bool allowOrbitDrag,
            bool allowZoom,
            const System::Math::Vector3& playerPos,
            const Engine::Scene::EntityRecord* lockedTarget,
            bool hasValidLockTarget);
        void UpdateDynamicFov(
            Engine::f32 udt,
            bool isDashing,
            Engine::Rendering::SceneCamera& outCamera);
        void ComputeNormalTpsPose(
            Engine::f32 udt,
            bool isDashing,
            const System::Math::Vector3& playerPos,
            const Engine::Scene::EntityRecord* lockedTarget,
            bool hasValidLockTarget,
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary* meshLibrary,
            System::Math::Vector3& outEye,
            System::Math::Vector3& outFocus);
        void ApplyCinematicOverrides(
            const System::Math::Vector3& playerPos,
            const Engine::Scene::World& world,
            Engine::Rendering::MeshLibrary* meshLibrary,
            const System::Math::Vector3& normalEye,
            const System::Math::Vector3& normalFocus,
            System::Math::Vector3& inOutEye,
            System::Math::Vector3& inOutFocus);
    };
} // namespace Game
