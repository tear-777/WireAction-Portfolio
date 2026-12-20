#include "ThirdPersonCameraController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "../Input/Input.h"
#include "Camera.h"

namespace
{
    bool BodyFitsInView(const Camera& camera, const AxisAlignedBoundingBox& bounds);

    constexpr float PadLookHoldTime = .5f;
    float SmoothRange(float value, float start, float end)
    {
        const float t = std::clamp((value-start)/(std::max)(.01f,end-start),0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    // Integrate the filtered angular velocity so capture and release are continuous at any frame rate.
    float SwingYawStep(float& rate, float desiredRate, float dt)
    {
        const float tau = desiredRate != 0.f ? .085f : .055f;
        const float difference = rate - desiredRate;
        const float blend = -std::expm1(-dt / tau);
        rate -= difference * blend;
        return desiredRate * dt + difference * tau * blend;
    }
    // Only the visible part of the dive inset gets the wire-catch timing.
    // Changes in the speed target and any inward correction keep their usual response.
    float FollowAfterWireCatch(float current, float target, float normalBlend,
        float& remainingInset, float elapsed, float timeTo80Percent)
    {
        if (remainingInset <= 0.f) return current + (target - current) * normalBlend;
        const float inset = std::clamp(target - current, 0.f, remainingInset);
        const float recovered = inset * -std::expm1(-1.609438f * elapsed / timeTo80Percent);
        remainingInset = inset - recovered;
        if (remainingInset < .0001f) remainingInset = 0.f;
        return current + (target - current - inset) * normalBlend + recovered;
    }
}

CameraModeSettings ThirdPersonCameraController::GetModeSettings(
    CameraMode mode)
{
    CameraModeSettings settings{};

    if (mode == CameraMode::Wire)
    {
        settings.distance = 6.0f;
        settings.highSpeedDistance = 6.8f;
        settings.targetHeight = 1.65f;
        settings.highSpeedTargetHeight = 1.85f;
        settings.lookAheadDistance = 1.75f;
        settings.autoAlignmentSpeed = 1.5f;
        settings.highSpeedAutoAlignmentSpeed = 3.0f;
        settings.maximumRoll = DirectX::XMConvertToRadians(4.5f);
        settings.followSpeed = 13.0f;
        settings.verticalFollowSpeed = 7.0f;
        settings.fieldOfView = 62.0f;
        settings.highSpeedFieldOfView = 68.0f;
        settings.boostFieldOfView = 2.0f;
    }

    return settings;
}

void ThirdPersonCameraController::SetMode(CameraMode mode)
{
    if (mode == CameraMode::Normal || mode == CameraMode::Wire)
    {
        m_mode = mode;
    }
}

CameraMode ThirdPersonCameraController::GetMode() const
{
    return m_mode;
}

void ThirdPersonCameraController::UpdateModeSettings(float deltaSeconds)
{
    const CameraModeSettings& target = m_mode == CameraMode::Wire ?
        m_wireSettings : m_normalSettings;
    const float interpolation =
        1.0f - std::exp(-m_modeBlendSpeed * deltaSeconds);

    const auto blend = [interpolation](float& current, float desired)
        {
            current += (desired - current) * interpolation;
        };

    blend(m_settings.distance, target.distance);
    blend(m_settings.highSpeedDistance, target.highSpeedDistance);
    blend(m_settings.targetHeight, target.targetHeight);
    blend(m_settings.highSpeedTargetHeight, target.highSpeedTargetHeight);
    blend(m_settings.followSpeed, target.followSpeed);
    blend(m_settings.verticalFollowSpeed, target.verticalFollowSpeed);
    blend(m_settings.lookAheadDistance, target.lookAheadDistance);
    blend(m_settings.autoAlignmentSpeed, target.autoAlignmentSpeed);
    blend(m_settings.highSpeedAutoAlignmentSpeed, target.highSpeedAutoAlignmentSpeed);
    blend(m_settings.maximumRoll, target.maximumRoll);
    blend(m_settings.rollSpeed, target.rollSpeed);
    blend(m_settings.fieldOfView, target.fieldOfView);
    blend(m_settings.highSpeedFieldOfView, target.highSpeedFieldOfView);
    blend(m_settings.boostFieldOfView, target.boostFieldOfView);
}

bool ThirdPersonCameraController::FindSafeCameraDistance(
    const DirectX::XMFLOAT3& origin,
    const DirectX::XMFLOAT3& direction,
    float maximumDistance,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    float& safeDistance, float probeRadius) const
{
    safeDistance = maximumDistance;
    const DirectX::XMVECTOR originVector = DirectX::XMLoadFloat3(&origin);
    const DirectX::XMVECTOR directionVector = DirectX::XMLoadFloat3(&direction);
    const DirectX::XMVECTOR radius = DirectX::XMVectorReplicate(probeRadius);
    std::vector<ColliderId> overlaps;

    // 球を包む小箱の移動範囲を、近い側から分割して検索する。
    // 既存OverlapAabbはAABB/OBBの両方に対応するため、物理側の変更は不要。
    // 点のサンプリングではなく区間全体を囲むので、薄い壁も飛び越さない。
    const auto findFirstObstacle = [&](auto&& self, float nearDistance,
        float farDistance, int depth) -> bool
        {
            const DirectX::XMVECTOR nearPoint = DirectX::XMVectorAdd(
                originVector, DirectX::XMVectorScale(directionVector, nearDistance));
            const DirectX::XMVECTOR farPoint = DirectX::XMVectorAdd(
                originVector, DirectX::XMVectorScale(directionVector, farDistance));

            AxisAlignedBoundingBox query{};
            DirectX::XMStoreFloat3(&query.minimum,
                DirectX::XMVectorSubtract(DirectX::XMVectorMin(nearPoint, farPoint), radius));
            DirectX::XMStoreFloat3(&query.maximum,
                DirectX::XMVectorAdd(DirectX::XMVectorMax(nearPoint, farPoint), radius));

            physicsWorld.OverlapAabb(query, overlaps, ignoredColliderId,
                ToCollisionMask(CollisionLayer::World));
            if (overlaps.empty())
            {
                return false;
            }

            // 残り区間は安全側に切り捨てる。最大誤差は通常1cm以下。
            if (farDistance - nearDistance <= 0.01f || depth >= 12)
            {
                safeDistance = (std::max)(0.0f, nearDistance - m_collisionPadding);
                return true;
            }

            const float middle = (nearDistance + farDistance) * 0.5f;
            return self(self, nearDistance, middle, depth + 1) ||
                self(self, middle, farDistance, depth + 1);
        };

    return findFirstObstacle(findFirstObstacle, 0.0f, maximumDistance, 0);
}

bool ThirdPersonCameraController::UpdateGamepadLookReturn(float horizontalSpeed,
    const DirectX::XMFLOAT3& previousVelocity, bool pillarFollow, float dt)
{
    using namespace DirectX;
    if (!m_gamepadFlightLook || m_hasCombatFocus) m_padLookReturnAge = -1.f;
    if (m_padLookReturnAge < 0.f || m_manualCameraActive) return false;
    m_padLookReturnAge += dt;
    const float elapsed = m_padLookReturnAge - PadLookHoldTime;
    if (elapsed <= 0.f) return true;

    const float ramp = (std::min)(elapsed / .22f, 1.f);
    const float blend = -std::expm1(-4.f * ramp * dt);
    const float pitchError = std::clamp(m_flightRestPitch, m_minimumPitch, m_maximumPitch) - m_pitch;
    m_pitch += pitchError * blend;
    const bool pitchReady = std::abs(pitchError) < XMConvertToRadians(.4f);
    const bool hasHeading = horizontalSpeed > 4.f && std::hypot(m_smoothedVelocity.x, m_smoothedVelocity.z) > 2.f;

    // The pillar follower already tracks angular velocity. Let it take yaw from
    // the held view immediately after the hold, while pitch settles separately.
    if (pillarFollow && hasHeading) {
        if (pitchReady) m_padLookReturnAge = -1.f;
        return false;
    }

    float remaining = 0.f;
    if (hasHeading) {
        // Remove the turn of the target before easing the player's look offset.
        // Chasing a moving heading with just a proportional gain never converges.
        const float heading = std::atan2(m_smoothedVelocity.x, m_smoothedVelocity.z);
        const float turn = std::hypot(previousVelocity.x, previousVelocity.z) > 2.f ?
            std::remainder(heading - std::atan2(previousVelocity.x, previousVelocity.z), XM_2PI) * ramp : 0.f;
        const float error = std::remainder(heading - m_yaw - turn, XM_2PI);
        const float limit = XMConvertToRadians(110.f) * ramp * dt;
        m_yaw += std::clamp(turn + error * blend, -limit, limit);
        remaining = std::abs(std::remainder(heading - m_yaw, XM_2PI));
    }
    // Do not hold other effects indefinitely on vertical flight or a turn
    // faster than the return limit. Normal following continues from this yaw.
    if (pitchReady && (remaining < XMConvertToRadians(2.f) || elapsed >= 2.5f))
        m_padLookReturnAge = -1.f;
    return true;
}

void ThirdPersonCameraController::Update(
    Camera& camera,
    const Input& input,
    const DirectX::XMFLOAT3& targetPosition,
    const DirectX::XMFLOAT3& targetVelocity,
    bool boosting,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    float deltaSeconds,
    std::optional<float> steeringYawLimit)
{
    if (deltaSeconds <= 0.0f)
    {
        return;
    }

    UpdateModeSettings(deltaSeconds);
    const bool pillarFollow = m_swingLoaded && m_traversalSteeringActive && m_mode == CameraMode::Wire &&
        !m_hasCombatFocus && ((m_inputOrbitView && m_inputOrbitCameraEnabled) || m_pillarTurnRate != 0.f);
    if (m_pillarView && (!pillarFollow || input.IsCameraControlActive())) {
        // Start a release or a manual orbit from the angle that was actually displayed.
        m_yaw = m_pillarView->yaw;
        m_swingFollowRate = m_pillarView->rate;
        m_pillarView.reset();
    }
    // Seed dragging from the last displayed eye, before the base collision solver
    // can shorten it. Subsequent manual frames have one persistent position owner.
    if (input.IsCameraControlActive() && !m_manualCameraActive && m_hasSmoothedTarget)
        CaptureManualOrbit(camera, m_hasLastFramingCenter ? m_lastFramingCenter : targetPosition);
    if (input.IsCameraControlActive()) {
        m_returnFromManual = false;
        m_recoveringWallFraming = false;
    } else {
        if (m_manualCameraActive && m_hasManualOrbit && m_hasLastFramingCenter) {
            using namespace DirectX;
            m_lastReturnEye = camera.GetPosition();
            m_returnCenter = m_lastFramingCenter;
            XMStoreFloat3(&m_returnOffset, XMVectorSubtract(XMLoadFloat3(&m_lastReturnEye),
                XMLoadFloat3(&m_returnCenter)));
            XMStoreFloat4(&m_returnRotation, XMQuaternionRotationMatrix(XMMatrixTranspose(camera.GetViewMatrix())));
            m_returnAge = 0.f;
            m_returnFromManual = true;
            // Resume automatic collision framing from the eye the player actually
            // saw. The base camera may already be aiming down the opposite wall.
            const float heldDistance = XMVectorGetX(XMVector3Length(XMLoadFloat3(&m_returnOffset)));
            m_recoveringWallFraming = m_manualOrbitUsedPassage || m_recoveringCameraDistance || std::abs(m_manualWallLookYaw) > .001f ||
                heldDistance + .01f < m_manualCaptureDistance;
            if (m_recoveringWallFraming)
            {
                m_framingOffset = m_returnOffset;
                m_hasFramingOffset = true;
            }
        }
        m_hasManualOrbit = false;
        m_manualOrbitUsedPassage = false;
    }
    m_framingVelocity = targetVelocity;

    // 速度方向の細かな変化を自動Yaw・先読み・Rollへ直接渡さない。
    const DirectX::XMVECTOR velocityVector =
        DirectX::XMLoadFloat3(&targetVelocity);

    if (!m_hasSmoothedVelocity)
    {
        m_smoothedVelocity = targetVelocity;
        m_hasSmoothedVelocity = true;
    }

    const auto previousVelocity = m_smoothedVelocity;
    const float velocityInterpolation =
        1.0f - std::exp(-m_velocitySmoothingSpeed * deltaSeconds);

    DirectX::XMStoreFloat3(
        &m_smoothedVelocity,
        DirectX::XMVectorLerp(
            DirectX::XMLoadFloat3(&m_smoothedVelocity),
            velocityVector,
            velocityInterpolation));

    // -----------------------------------------
    // 着地カメラ演出を通常状態へ戻す
    // -----------------------------------------

    const float landingEffectDecay =
        std::exp(
            -m_landingEffectReturnSpeed *
            deltaSeconds);

    m_currentLandingVerticalOffset *=
        landingEffectDecay;

    m_currentLandingPitchOffset *=
        landingEffectDecay;

    // -----------------------------------------
    // 手動カメラ操作
    // -----------------------------------------

    bool manualRotation = false;
    // Steering changes the gameplay heading; the display follows actual travel separately.
    if (m_normalFlightFollow && m_traversalSteeringActive) {
        float step = input.GetMoveX() * DirectX::XMConvertToRadians(m_flightSteeringDegreesPerSecond) * deltaSeconds;
        if (steeringYawLimit) {
            const float side = std::copysign(1.f, step);
            const float room = side * std::remainder(*steeringYawLimit-m_steeringYaw, DirectX::XM_2PI);
            step = side * std::clamp(room, 0.f, std::abs(step));
        }
        m_steeringYaw += step;
    }
    m_manualCameraActive = input.IsCameraControlActive();
    m_manualLookDelta = {};

    if (input.IsCameraControlActive())
    {
        const int mouseDeltaX =
            input.IsMouseCaptured() ? input.GetMouseDeltaX() : 0;

        const int mouseDeltaY =
            input.IsMouseCaptured() ? input.GetMouseDeltaY() : 0;

        const float sensitivityRadians =
            DirectX::XMConvertToRadians(
                m_mouseSensitivityDegrees);

        const float yawDelta = mouseDeltaX * sensitivityRadians +
            input.GetLookX() * DirectX::XMConvertToRadians(m_gamepadYawSpeed) * deltaSeconds;
        const float pitchDelta = -mouseDeltaY * sensitivityRadians +
            input.GetLookY() * DirectX::XMConvertToRadians(m_gamepadPitchSpeed) * deltaSeconds;
        m_manualLookDelta = {yawDelta, pitchDelta};
        m_yaw += yawDelta;
        m_pitch += pitchDelta;

        m_pitch =
            std::clamp(
                m_pitch,
                m_minimumPitch,
                m_maximumPitch);

        if ((m_traversalSteeringActive || m_hasCombatFocus) && !m_normalFlightFollow && !m_gamepadFlightLook)
        {
            m_steeringYaw += yawDelta;
            m_steeringPitch = std::clamp(m_steeringPitch + pitchDelta, m_minimumPitch, m_maximumPitch);
        }

        // マウスが実際に動いた場合、
        // 一定時間は自動回転を停止する
        if (yawDelta != 0 || pitchDelta != 0)
        {
            manualRotation = true;
            if (m_gamepadFlightLook) m_padLookReturnAge = 0.f;
            m_manualRotationSuppressionTimer = m_gamepadFlightLook ? PadLookHoldTime : m_manualRotationSuppressionDuration;
        }
    }

    // 自動回転停止時間を減らす
    m_manualRotationSuppressionTimer -=
        deltaSeconds;

    m_manualRotationSuppressionTimer =
        (std::max)(
            m_manualRotationSuppressionTimer,
            0.0f);

    // -----------------------------------------
    // 進行方向への弱い自動回転
    // -----------------------------------------

    const float horizontalSpeed =
        std::sqrt(
            targetVelocity.x *
            targetVelocity.x +

            targetVelocity.z *
            targetVelocity.z);

    UpdateInputOrbitView(targetVelocity,deltaSeconds);
    UpdateFlightComposition(targetVelocity,deltaSeconds);
    const bool allowCombatTracking = m_hasCombatFocus && !m_manualCameraActive &&
        m_manualRotationSuppressionTimer <= 0;
    m_combatLookBlend += ((allowCombatTracking ? .4f : 0.f) - m_combatLookBlend) *
        (1.f - std::exp(-6.f * deltaSeconds));
    if (allowCombatTracking)
    {
        const float dx = m_combatFocus.x - targetPosition.x;
        const float dz = m_combatFocus.z - targetPosition.z;
        if (dx*dx + dz*dz > .01f)
        {
            const float error = std::atan2(std::sin(std::atan2(dx,dz)-m_yaw), std::cos(std::atan2(dx,dz)-m_yaw));
            const float angularVelocity = (dx*targetVelocity.z-dz*targetVelocity.x)/(dx*dx+dz*dz);
            const float step = error * (1.f - std::exp(-10.f * deltaSeconds)) + angularVelocity*deltaSeconds;
            const float limit = DirectX::XMConvertToRadians(m_combatExitTracking ? 120.f : 360.f) * deltaSeconds;
            m_yaw += std::clamp(step, -limit, limit);
        }
    }
    const bool swingView = (m_swingLoaded || m_frameAscent) && m_mode == CameraMode::Wire &&
        m_traversalSteeringActive && !m_hasCombatFocus;
    const bool returningFromPadLook = UpdateGamepadLookReturn(
        horizontalSpeed, previousVelocity, pillarFollow, deltaSeconds);
    const bool swingFollow = swingView && !returningFromPadLook && !m_manualCameraActive && m_manualRotationSuppressionTimer <= 0;
    if (pillarFollow && swingFollow && horizontalSpeed > 4.f) {
        if (!m_pillarView) m_pillarView = PillarView{m_yaw, m_swingFollowRate};
        const float heading = std::atan2(targetVelocity.x, targetVelocity.z);
        const float error = std::remainder(heading - m_pillarView->yaw, DirectX::XM_2PI);
        const float turnRate = m_inputOrbitView ? m_measuredTurnRate : m_pillarTurnRate;
        const float limit = DirectX::XMConvertToRadians(m_swingYawRate);
        const float rate = std::clamp(error * m_swingYawResponse + turnRate * (1.f - m_turnViewLag), -limit, limit);
        m_pillarView->yaw += SwingYawStep(m_pillarView->rate, rate, deltaSeconds);
    } else if (m_pillarView) {
        m_pillarView->yaw += SwingYawStep(m_pillarView->rate, 0.f, deltaSeconds);
    }
    float desiredSwingRate = 0.f;
    float bridgeViewStep = 0.f;
    if (swingFollow && m_swingLoaded && horizontalSpeed > 4.f) {
        const float heading = std::atan2(m_smoothedVelocity.x, m_smoothedVelocity.z);
        const float entry = std::atan2(m_swingHeading.x, m_swingHeading.z);
        const float turn = std::abs(std::remainder(heading-entry, DirectX::XM_2PI));
        const float weight = m_pillarTurnRate != 0.f ? 1.f : std::clamp((turn-DirectX::XMConvertToRadians(m_swingTurnStart)) /
            DirectX::XMConvertToRadians(m_swingTurnFade), 0.f, 1.f);
        const float error = std::remainder(heading-m_yaw, DirectX::XM_2PI);
        const float limit = DirectX::XMConvertToRadians(m_swingYawRate);
        const float response = m_swingYawResponse * (1.f-m_turnViewLag*std::abs(m_turnViewWeight));
        desiredSwingRate = weight * std::clamp(error*response + m_pillarTurnRate, -limit, limit);
        if (m_bridgeArcView && m_bridgeArcCameraEnabled) {
            // Straight bridge passes can begin side-on. Fill the unused yaw
            // follow weight visually, without steering the next wire shot.
            const float deadZone = DirectX::XMConvertToRadians(2.f);
            const float offset = std::copysign((std::max)(0.f, std::abs(error) - deadZone), error);
            const float maxStep = limit * deltaSeconds;
            bridgeViewStep = (1.f - weight) * std::clamp(
                offset * -std::expm1(-response * deltaSeconds), -maxStep, maxStep);
        }
    }
    const bool freeExit = !returningFromPadLook && m_mode == CameraMode::Normal && m_traversalSteeringActive &&
        !m_manualCameraActive && !m_hasCombatFocus && m_manualRotationSuppressionTimer <= 0;
    if ((swingFollow || freeExit) && m_swingYawRate > 0.f &&
        (desiredSwingRate != 0.f || std::abs(m_swingFollowRate) > .001f)) {
        // Integrate a filtered angular velocity rather than jumping to the fixed-step
        // pillar velocity on capture, or stopping instantly on release.
        const float step = SwingYawStep(m_swingFollowRate, desiredSwingRate, deltaSeconds);
        m_yaw += step;
        if (!m_gamepadFlightLook)
            m_swingAimOffset = std::remainder(m_swingAimOffset + step, DirectX::XM_2PI);
    } else m_swingFollowRate = 0.f;
    // A held pad swing aims the next shot along its physical tangent, even while looking away.
    if (m_gamepadFlightLook && swingView && m_swingLoaded && horizontalSpeed > .1f)
        m_swingAimOffset = std::remainder(std::atan2(targetVelocity.x, targetVelocity.z) - m_steeringYaw, DirectX::XM_2PI);
    m_yaw += bridgeViewStep;
    if (!returningFromPadLook && m_normalFlightFollow && m_traversalSteeringActive && !swingView &&
        m_swingFollowRate == 0.f && !m_manualCameraActive && m_manualRotationSuppressionTimer <= 0.f && horizontalSpeed > 4.f)
    {
        const float heading = std::atan2(m_smoothedVelocity.x, m_smoothedVelocity.z);
        const float error = std::remainder(heading - m_yaw, DirectX::XM_2PI);
        const float deadZone = DirectX::XMConvertToRadians(4.f);
        const float correction = std::copysign((std::max)(0.f, std::abs(error) - deadZone), error);
        const float limit = DirectX::XMConvertToRadians(95.f) * deltaSeconds;
        m_yaw += std::clamp(correction * -std::expm1(-3.f * deltaSeconds), -limit, limit);
    }
    if (!returningFromPadLook && !m_normalFlightFollow && !swingView && m_swingFollowRate == 0.f && m_enableAutomaticFlightAngles && !m_hasCombatFocus && !m_manualCameraActive && !manualRotation &&
        m_manualRotationSuppressionTimer <=
        0.0f &&
        horizontalSpeed >=
        m_autoAlignmentMinimumSpeed)
    {
        // Z+を基準にした進行方向のYaw
        const float targetYaw =
            std::atan2(
                m_smoothedVelocity.x,
                m_smoothedVelocity.z);

        // -π～+πの最短角度差
        const float yawDifference =
            std::atan2(
                std::sin(
                    targetYaw -
                    m_yaw),

                std::cos(
                    targetYaw -
                    m_yaw));

        // 小さな速度方向のブレでは
        // カメラを動かさない
        if (std::abs(yawDifference) >
            m_autoAlignmentDeadZone)
        {
            float alignmentSpeedRatio =
                1.0f;

            const float speedRange =
                m_autoAlignmentMaximumSpeed -
                m_autoAlignmentMinimumSpeed;

            if (speedRange >
                0.000001f)
            {
                alignmentSpeedRatio =
                    std::clamp(
                        (
                            horizontalSpeed -
                            m_autoAlignmentMinimumSpeed
                            ) /
                        speedRange,
                        0.0f,
                        1.0f);
            }

            // 低速域での自動旋回を弱くする
            alignmentSpeedRatio *=
                alignmentSpeedRatio;

            const float currentAlignmentSpeed =
                m_settings.autoAlignmentSpeed +
                (
                    m_settings.highSpeedAutoAlignmentSpeed -
                    m_settings.autoAlignmentSpeed
                    ) *
                alignmentSpeedRatio;

            const float alignmentInterpolation =
                1.0f -
                std::exp(
                    -currentAlignmentSpeed *
                    deltaSeconds);

            // デッドゾーンを超えた分だけ旋回することで、
            // 境界付近での細かな振動を防ぐ
            const float effectiveYawDifference =
                yawDifference -
                std::copysign(
                    m_autoAlignmentDeadZone,
                    yawDifference);

            m_yaw +=
                effectiveYawDifference *
                alignmentInterpolation;
        }
    }

    if (!m_traversalSteeringActive && !m_hasCombatFocus && !m_gamepadFlightLook)
    {
        m_steeringYaw = m_yaw;
        m_steeringPitch = m_pitch;
    }

    // -----------------------------------------
    // 速度に応じたカメラ先読み
    // -----------------------------------------

    const float velocityLength =
        std::sqrt(
            targetVelocity.x *
            targetVelocity.x +

            targetVelocity.y *
            targetVelocity.y +

            targetVelocity.z *
            targetVelocity.z);

    float speedRatio =
        0.0f;

    if (m_lookAheadMaximumSpeed >
        0.000001f)
    {
        speedRatio =
            std::clamp(
                velocityLength /
                m_lookAheadMaximumSpeed,
                0.0f,
                1.0f);
    }

    // 先読み方向を平滑化し、上下成分を水平成分より弱くする。
    DirectX::XMVECTOR lookDirection =
        DirectX::XMVectorMultiply(
            DirectX::XMLoadFloat3(&m_smoothedVelocity),
            DirectX::XMVectorSet(1.0f, m_verticalLookAheadScale, 1.0f, 0.0f));

    const float lookDirectionLength =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Length(lookDirection));

    constexpr float epsilon = 0.000001f;

    if (lookDirectionLength > epsilon)
    {
        lookDirection = DirectX::XMVectorScale(
            lookDirection,
            1.0f / lookDirectionLength);
    }
    else
    {
        lookDirection = DirectX::XMVectorZero();
    }

    const float currentLookAheadDistance =
        m_settings.lookAheadDistance *
        speedRatio;

    // -----------------------------------------
    // 速度に応じた注視点の高さ
    // -----------------------------------------

    // 低速時の変化を抑え高速域で注視点を大きく上げる
    const float targetHeightRatio =
        speedRatio *
        speedRatio;

    // -----------------------------------------
    // 仮想アンカー注視の補間
    // -----------------------------------------

    const float targetWireFocusBlend =
        m_hasWireFocusTarget ?
        1.0f :
        0.0f;

    const float wireFocusInterpolation =
        1.0f -
        std::exp(
            -m_wireFocusBlendSpeed *
            deltaSeconds);

    m_currentWireFocusBlend +=
        (
            targetWireFocusBlend -
            m_currentWireFocusBlend
            ) *
        wireFocusInterpolation;

    const float desiredTargetHeight =
        m_settings.targetHeight +
        (
            m_settings.highSpeedTargetHeight -
            m_settings.targetHeight
            ) *
        targetHeightRatio;

    const float heightInterpolation =
        1.0f -
        std::exp(
            -m_targetHeightChangeSpeed *
            deltaSeconds);

    m_smoothedTargetHeight +=
        (
            desiredTargetHeight -
            m_smoothedTargetHeight
            ) *
        heightInterpolation;

    // 本来追従したい注視位置
    DirectX::XMFLOAT3 desiredTarget{};

    DirectX::XMStoreFloat3(
        &desiredTarget,
        DirectX::XMVectorAdd(
            DirectX::XMVectorAdd(
                DirectX::XMLoadFloat3(&targetPosition),
                DirectX::XMVectorSet(0.0f, m_smoothedTargetHeight, 0.0f, 0.0f)),
            DirectX::XMVectorScale(
                lookDirection,
                currentLookAheadDistance)));

    // -----------------------------------------
    // 仮想アンカー方向へ注視点を弱く寄せる
    // -----------------------------------------

    if (m_currentWireFocusBlend >
        0.0001f)
    {
        float anchorDirectionX =
            m_wireFocusTarget.x -
            targetPosition.x;

        float anchorDirectionY =
            m_wireFocusTarget.y -
            targetPosition.y;

        float anchorDirectionZ =
            m_wireFocusTarget.z -
            targetPosition.z;

        const float anchorDistance =
            std::sqrt(
                anchorDirectionX *
                anchorDirectionX +
                anchorDirectionY *
                anchorDirectionY +
                anchorDirectionZ *
                anchorDirectionZ);

        if (anchorDistance > epsilon)
        {
            const float inverseAnchorDistance =
                1.0f /
                anchorDistance;

            anchorDirectionX *=
                inverseAnchorDistance;

            anchorDirectionY *=
                inverseAnchorDistance;

            anchorDirectionZ *=
                inverseAnchorDistance;

            // 遠いアンカーほど補正を強くするが、
            // 最大値を超えないようにする
            float focusOffset =
                (std::min)(
                    anchorDistance *
                    m_wireFocusStrength,
                    m_maximumWireFocusOffset);

            // 進行方向に残る距離をワイヤー全長で割る。水平成分だけを
            // 正規化すると、橋の真下で前後が反転し、注視点が急に下がる。
            if (horizontalSpeed > epsilon)
            {
                const float ahead = (targetVelocity.x * anchorDirectionX +
                                     targetVelocity.z * anchorDirectionZ) / horizontalSpeed;
                const float behind = 1.f - SmoothRange(ahead, -.25f, .25f);
                // 静止中の踏ん張りやほぼ垂直な飛行では、微小な横速度を無視する。
                focusOffset *= 1.f - .75f * behind * SmoothRange(horizontalSpeed, 0.f, 2.f);
            }

            focusOffset *=
                m_currentWireFocusBlend;

            desiredTarget.x +=
                anchorDirectionX *
                focusOffset;

            desiredTarget.y +=
                anchorDirectionY *
                focusOffset;

            desiredTarget.z +=
                anchorDirectionZ *
                focusOffset;
        }
    }

    // During ordinary flight keep the orbit pivot on the player. Velocity/anchor
    // look-ahead and vertical lag otherwise trigger a second framing correction
    // at takeoff even when automatic angle offsets themselves are disabled.
    if (!m_enableAutomaticFlightAngles && !m_hasCombatFocus &&
        (m_mode == CameraMode::Wire || m_traversalSteeringActive))
    {
        desiredTarget = {targetPosition.x, targetPosition.y + m_smoothedTargetHeight, targetPosition.z};
        m_smoothedTarget = desiredTarget;
    }

    // 最初のフレームは補間せず、正しい位置へ配置する
    if (!m_hasSmoothedTarget)
    {
        m_smoothedTarget =
            desiredTarget;

        m_hasSmoothedTarget =
            true;
    }

    // -----------------------------------------
    // 水平・上下を分けたカメラ追従
    // -----------------------------------------

    float horizontalFollowInterpolation =
        1.0f -
        std::exp(
            -m_settings.followSpeed *
            deltaSeconds);

    horizontalFollowInterpolation =
        std::clamp(
            horizontalFollowInterpolation,
            0.0f,
            1.0f);

    float verticalFollowInterpolation =
        1.0f -
        std::exp(
            -m_settings.verticalFollowSpeed *
            deltaSeconds);

    verticalFollowInterpolation =
        std::clamp(
            verticalFollowInterpolation,
            0.0f,
            1.0f);

    // 水平方向はプレイヤーへ素早く追従する
    m_smoothedTarget.x +=
        (
            desiredTarget.x -
            m_smoothedTarget.x
            ) *
        horizontalFollowInterpolation;

    m_smoothedTarget.z +=
        (
            desiredTarget.z -
            m_smoothedTarget.z
            ) *
        horizontalFollowInterpolation;

    // 上下方向は少し遅れて追従する
    m_smoothedTarget.y +=
        (
            desiredTarget.y -
            m_smoothedTarget.y
            ) *
        verticalFollowInterpolation;

    // 上下方向の遅れが大きくなりすぎないようにする
    if (m_maximumVerticalLag >= 0.0f)
    {
        const float minimumTargetY =
            desiredTarget.y -
            m_maximumVerticalLag;

        const float maximumTargetY =
            desiredTarget.y +
            m_maximumVerticalLag;

        m_smoothedTarget.y =
            std::clamp(
                m_smoothedTarget.y,
                minimumTargetY,
                maximumTargetY);
    }

    // この後のカメラ計算では補間後の位置を使う
    DirectX::XMFLOAT3 target =
        m_smoothedTarget;

    // 着地した瞬間だけ注視位置を少し下へ沈める
    target.y +=
        m_currentLandingVerticalOffset;

    // 上昇中は少し空を広く、下降中は着地点を早めに見せる。
    // 戦闘中は敵を上側へ収めやすい角度を足す。右ドラッグ中は操作を最優先する。
    float desiredTraversalPitchOffset = 0.0f;
    if (swingFollow && m_frameAscent && targetVelocity.y > m_swingRiseStart) {
        const float rise = std::clamp((m_smoothedVelocity.y-m_swingRiseStart)/m_swingRiseFade, 0.f, 1.f);
        desiredTraversalPitchOffset = DirectX::XMConvertToRadians(m_swingPitchMax) * rise;
    }
    else if (!swingView && m_enableAutomaticFlightAngles && m_mode == CameraMode::Wire && !m_manualCameraActive)
    {
        const float upwardRatio = std::clamp(m_smoothedVelocity.y / 18.0f, 0.0f, 1.0f);
        const float downwardRatio = std::clamp(-m_smoothedVelocity.y / 24.0f, 0.0f, 1.0f);
        desiredTraversalPitchOffset += upwardRatio * m_upwardTraversalPitch;
        desiredTraversalPitchOffset -= downwardRatio * m_downwardTraversalPitch;

        if (m_hasCombatFocus)
        {
            const float enemyHeightRatio = std::clamp(
                (m_combatFocus.y - targetPosition.y) / 12.0f, 0.0f, 1.0f);
            desiredTraversalPitchOffset += m_combatTraversalPitch +
                enemyHeightRatio * m_combatHeightPitch;
        }
    }
    float pitchResponse=swingView ? m_swingPitchResponse : m_traversalPitchBlendSpeed;
    // Bridge arc replaces the existing pitch goal; there is still only one
    // pitch filter and one collision-checked camera position.
    SelectBridgeArcPitch(targetVelocity,desiredTraversalPitchOffset,pitchResponse);
    UpdateFallView(input,targetVelocity,physicsWorld,ignoredColliderId,deltaSeconds,
        desiredTraversalPitchOffset,pitchResponse);
    // Keep looking ahead through a release and a short slack interval. A jump,
    // bridge exit or pillar release on its own cannot start a climbing shot.
    m_climbViewActive = IsOrdinaryTraversalView() && targetVelocity.y > 2.f &&
        (m_climbViewActive || m_diveWireState == DiveWireState::Pulling);
    const float traversalPitchInterpolation = -std::expm1(-pitchResponse * deltaSeconds);
    m_traversalPitchOffset +=
        (desiredTraversalPitchOffset - m_traversalPitchOffset) * traversalPitchInterpolation;

    // 通常のPitchへ着地演出と、操作から独立した移動演出を加える。
    const float renderedPitch =
        std::clamp(
            m_pitch +
            (m_enableAutomaticFlightAngles ? m_currentLandingPitchOffset : 0.0f) +
            m_traversalPitchOffset,
            m_minimumPitch,
            m_maximumPitch);

    const float cosinePitch =
        std::cos(
            renderedPitch);

    // カメラからターゲットを見る方向
    const DirectX::XMFLOAT3 forward
    {
        std::sin(DisplayYaw()) *
            cosinePitch,

        std::sin(renderedPitch),

        std::cos(DisplayYaw()) *
            cosinePitch
    };

    // ターゲットからカメラへ向かう方向
    const DirectX::XMFLOAT3
        targetToCameraDirection
    {
        -forward.x,
        -forward.y,
        -forward.z
    };

    // -----------------------------------------
    // 速度に応じたカメラ距離
    // -----------------------------------------

    float distanceSpeedRatio =
        0.0f;

    if (m_distanceMaximumSpeed >
        0.000001f)
    {
        distanceSpeedRatio =
            std::clamp(
                velocityLength /
                m_distanceMaximumSpeed,
                0.0f,
                1.0f);
    }

    // 低速時の変化を弱くし、
    // 高速域でカメラが大きく引くようにする
    distanceSpeedRatio *=
        distanceSpeedRatio;

    // Airborne traversal keeps one speed/distance curve across attach/release.
    // Reuse the saved wire settings, without mode-blending this particular curve.
    // Ground and combat retain their existing modes; the distance filter and
    // collision solver below still own transitions and safety.
    const bool sharedDistance=m_unifiedTraversalDistance && !m_hasCombatFocus &&
        (m_traversalSteeringActive || m_mode==CameraMode::Wire || m_freeFallAirborne);
    const auto& distanceSettings=sharedDistance ? m_wireSettings : m_settings;
    const float speedBasedDistance =
        distanceSettings.distance +
        (
            distanceSettings.highSpeedDistance -
            distanceSettings.distance
            ) *
        distanceSpeedRatio;

    const float diveDistance = speedBasedDistance - (std::min)(m_diveDistanceReduction * m_diveFramingWeight,
        (std::max)(0.f, speedBasedDistance - m_minimumDistance));
    if (m_smoothedDesiredDistance <
        0.0f)
    {
        // 最初のフレームでは補間せず配置する
        m_smoothedDesiredDistance =
            diveDistance;
    }

    const float distanceInterpolation =
        1.0f -
        std::exp(
            -m_distanceChangeSpeed *
            deltaSeconds);

    const float heldTime = (std::min)(m_catchDelayRemaining, deltaSeconds);
    m_catchDelayRemaining -= heldTime;
    m_smoothedDesiredDistance = FollowAfterWireCatch(m_smoothedDesiredDistance, diveDistance,
        distanceInterpolation, m_catchDistanceRemaining, deltaSeconds - heldTime, m_catchDistanceTime80);

    // 先読み・追従遅れによって注視位置自体が壁の向こうへ行く場合も、
    // プレイヤー側から安全な位置までに制限する。プレイヤー位置は変更しない。
    DirectX::XMFLOAT3 playerFocus{};
    DirectX::XMStoreFloat3(
        &playerFocus,
        DirectX::XMVectorAdd(
            DirectX::XMLoadFloat3(&targetPosition),
            DirectX::XMVectorSet(0.0f, m_smoothedTargetHeight, 0.0f, 0.0f)));

    const DirectX::XMVECTOR focusOffset = DirectX::XMVectorSubtract(
        DirectX::XMLoadFloat3(&target),
        DirectX::XMLoadFloat3(&playerFocus));
    const float focusDistance = DirectX::XMVectorGetX(
        DirectX::XMVector3Length(focusOffset));

    if (focusDistance > epsilon)
    {
        DirectX::XMFLOAT3 focusDirection{};
        DirectX::XMStoreFloat3(&focusDirection,
            DirectX::XMVectorScale(focusOffset, 1.0f / focusDistance));
        float safeFocusDistance = focusDistance;
        if (FindSafeCameraDistance(playerFocus, focusDirection, focusDistance,
            physicsWorld, ignoredColliderId, safeFocusDistance, m_collisionRadius))
        {
            DirectX::XMStoreFloat3(&target,
                DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&playerFocus),
                    DirectX::XMVectorScale(
                        DirectX::XMLoadFloat3(&focusDirection), safeFocusDistance)));

            // 次フレームも壁の向こうの位置から追従を再開しない。
            m_smoothedTarget = target;
            m_smoothedTarget.y -= m_currentLandingVerticalOffset;
        }
    }

    // 本来の距離まで調べ、最も近い障害物より手前に収める。
    // MinimumDistanceは好みの下限であり、安全距離を押し広げない。
    // Count the existing target-follow lag toward the acceleration effect's
    // budget. Do not introduce a second target-position or rotation filter.
    const float existingLag = velocityLength > .001f ? (std::max)(0.f,
        ((playerFocus.x-target.x)*targetVelocity.x+(playerFocus.y-target.y)*targetVelocity.y+
         (playerFocus.z-target.z)*targetVelocity.z)/velocityLength) : 0.f;
    // Keep the return of the visible distance but discard the swing's last
    // acceleration sample, including a short impulse right before release.
    const bool swingDistance = swingView || m_bridgeArcView || m_inputOrbitView;
    if (m_distanceFromSwing && !swingDistance) m_distanceAcceleration = {};
    m_distanceFromSwing = swingDistance;
    const bool accelerationAllowed = (m_traversalSteeringActive || m_mode==CameraMode::Wire) &&
        !m_hasCombatFocus && !m_manualCameraActive && !m_returnFromManual &&
        m_padLookReturnAge < 0.f && m_manualRotationSuppressionTimer<=0.f;
    const float accelerationDistance=UpdateAccelerationDistance(velocityLength,existingLag,
        accelerationAllowed,deltaSeconds);
    m_appliedPullback = accelerationDistance;
    const float idealDistance =
        (std::max)(m_smoothedDesiredDistance, m_minimumDistance)+accelerationDistance;
    float safeDistance = idealDistance;
    const bool distanceObstructed = FindSafeCameraDistance(
        target, targetToCameraDirection, idealDistance,
        physicsWorld, ignoredColliderId, safeDistance, m_collisionRadius);
    ResolveCameraDistance(idealDistance, safeDistance, distanceObstructed, deltaSeconds);
    // 壁際では安全判定を優先しつつ、表示角が一瞬で通常の上限へ戻るのを防ぐ。
    const bool allowDive = HasClearFlightView() && !m_wallKickActive && !m_hasCombatFocus;
    m_flightMotion.UpdateDive(m_flightCameraSettings.dive, allowDive ? m_diveFramingWeight : 0.f,
        deltaSeconds, heldTime, m_catchDistanceTime80);
    // Never store a hidden distance kick to replay when a wall clears.
    if (distanceObstructed) {
        m_distanceAcceleration = {};
        m_accelerationDistance = 0.f;
    }

    DirectX::XMFLOAT3 cameraPosition{};
    DirectX::XMStoreFloat3(&cameraPosition,
        DirectX::XMVectorAdd(
            DirectX::XMLoadFloat3(&target),
            DirectX::XMVectorScale(
                DirectX::XMLoadFloat3(&targetToCameraDirection), m_currentDistance)));

    if (m_currentDistance <= epsilon)
    {
        // 極端に狭い場所でも視線ベクトルをゼロにしない。
        DirectX::XMStoreFloat3(&target,
            DirectX::XMVectorAdd(
                DirectX::XMLoadFloat3(&cameraPosition),
                DirectX::XMVectorScale(DirectX::XMLoadFloat3(&forward), 0.1f)));
    }

    // -----------------------------------------
    // ワイヤー旋回時のカメラRoll
    // -----------------------------------------

    // カメラの水平右方向
    const DirectX::XMFLOAT3 rollRight
    {
        std::cos(DisplayYaw()),

        0.0f,

        -std::sin(DisplayYaw())
    };

    UpdateTurnRoll(targetPosition,targetVelocity,deltaSeconds);

    // -----------------------------------------
    // Rollを反映したUp方向を計算
    // -----------------------------------------

    const DirectX::XMVECTOR
        rollForwardVector =
        DirectX::XMLoadFloat3(
            &forward);

    const DirectX::XMVECTOR
        rollRightVector =
        DirectX::XMLoadFloat3(
            &rollRight);

    const DirectX::XMVECTOR
        baseUpVector =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3Cross(
                rollForwardVector,
                rollRightVector));

    DirectX::XMFLOAT3 baseUp{};

    DirectX::XMStoreFloat3(
        &baseUp,
        baseUpVector);

    const float cosineRoll =
        std::cos(
            m_currentRoll);

    const float sineRoll =
        std::sin(
            m_currentRoll);

    // Forward軸を中心にUp方向を回転
    const DirectX::XMFLOAT3 rolledUp
    {
        baseUp.x *
            cosineRoll -
        rollRight.x *
            sineRoll,

        baseUp.y *
            cosineRoll -
        rollRight.y *
            sineRoll,

        baseUp.z *
            cosineRoll -
        rollRight.z *
            sineRoll
    };

    UpdateFlightCues(velocityLength, deltaSeconds);
    // Temporary offsets never feed the next tracking sample.
    const float trackingFov = m_fovBeforeSpeedCue.value_or(camera.GetFieldOfView());
    m_fovBeforeSpeedCue.reset();
    float desiredFieldOfView, fieldOfViewInterpolation;
    if (m_hasCombatFocus)
    {
        const float ratio = std::clamp((velocityLength - m_fieldOfViewStartSpeed) /
            (std::max)(.01f, m_fieldOfViewMaximumSpeed - m_fieldOfViewStartSpeed), 0.f, 1.f);
        const float boost = boosting && m_mode == CameraMode::Wire ? m_settings.boostFieldOfView : 0.f;
        desiredFieldOfView = (std::min)(m_maximumFieldOfView, boost + m_settings.fieldOfView +
            (m_settings.highSpeedFieldOfView - m_settings.fieldOfView) * ratio * ratio);
        fieldOfViewInterpolation = 1.f - std::exp(-m_fieldOfViewChangeSpeed * deltaSeconds);
    }
    else
    {
        // Use one speed response across attachment and released flight.
        const float smoothRatio = FlightFovRatio(velocityLength);
        const bool flying = m_traversalSteeringActive || m_mode == CameraMode::Wire || m_freeFallAirborne;
        const float fallRatio = std::clamp(
            (-targetVelocity.y - m_fallFieldOfViewStart) /
            (std::max)(.01f, m_fallFieldOfViewMaximum-m_fallFieldOfViewStart), 0.f, 1.f);
        const float fallFov = flying && m_fallFieldOfViewEnabled ?
            m_fallFieldOfViewAmount * fallRatio*fallRatio*(3.f-2.f*fallRatio) : 0.f;
        const float speedFov = flying && m_speedFieldOfViewEnabled ?
            m_speedFieldOfViewAmount * smoothRatio : 0.f;
        // One owner and one response: release/reattach never resets the FOV.
        desiredFieldOfView = (std::min)(m_maximumFieldOfView,
            (flying ? m_wireSettings.fieldOfView : m_normalSettings.fieldOfView) +
            (std::max)(speedFov, fallFov));
        desiredFieldOfView -= (std::min)(m_diveFovReduction * m_diveFramingWeight,
            (std::max)(0.f, desiredFieldOfView - 40.f));
        const float seconds = desiredFieldOfView > trackingFov ?
            m_speedFieldOfViewRiseTime : m_speedFieldOfViewFallTime;
        fieldOfViewInterpolation = -std::expm1(-deltaSeconds / (std::max)(.01f, seconds));
    }

    camera.SetFieldOfView(FollowAfterWireCatch(trackingFov, desiredFieldOfView,
        fieldOfViewInterpolation, m_catchFovRemaining, deltaSeconds, m_catchFovTime80));

    camera.SetPosition(
        cameraPosition.x,
        cameraPosition.y,
        cameraPosition.z);

    // 位置・Yaw/Pitchの操作値は変えず、成功中の視線だけを滑らかに補助する。
    const float kickBlend = 1.0f - std::exp(-wallKickCameraBlendSpeed * deltaSeconds);
    m_wallKickLookOffset += ((m_enableAutomaticFlightAngles && m_wallKickActive ? wallKickLookAheadUp : 0.0f) -
        m_wallKickLookOffset) * kickBlend;
    // 極端に近いカメラで視線が急角度にならないよう補正量を制限する。
    const float kickOffset = m_wallKickLookOffset *
        std::clamp(m_currentDistance / 3.0f, 0.0f, 1.0f);
    camera.SetTarget(
        target.x,
        target.y + kickOffset,
        target.z);

    camera.SetUpDirection(
        rolledUp.x,
        rolledUp.y,
        rolledUp.z);
}

void ThirdPersonCameraController::UpdateFallView(const Input& input,
    const DirectX::XMFLOAT3& velocity, const PhysicsWorld& world, ColliderId ignored,
    float dt, float& goal, float& response)
{
    const bool wasOwned=m_fallPitchOwned;
    m_fallPitchOwned=false;
    const bool allowed = m_fallCameraEnabled && !m_hasCombatFocus &&
        !m_manualCameraActive && m_manualRotationSuppressionTimer<=0.f && dt<=.25f;
    const bool freeDive = allowed && m_freeFallAirborne && m_mode==CameraMode::Normal &&
        !m_bridgeArcOwned && velocity.y < -m_fallCameraSpeed;
    // Only a sustained drop above a surface can arm this effect. Once armed,
    // keep the framing through the approach and slack until the wire takes load.
    const bool attached = allowed && m_mode == CameraMode::Wire;
    if (!allowed || (!m_freeFallAirborne && m_diveWireState == DiveWireState::None)) {
        m_catchFovRemaining = m_catchDistanceRemaining = m_catchDelayRemaining = 0.f;
    } else if (attached && m_diveWireState == DiveWireState::Pulling && m_diveFramingWeight > 0.f) {
        m_catchFovRemaining = m_diveFovReduction * m_diveFramingWeight;
        m_catchDistanceRemaining = m_diveDistanceReduction * m_diveFramingWeight;
        m_catchDelayRemaining = m_catchDistanceDelay;
    }
    if (!(freeDive || (attached && m_diveWireState == DiveWireState::Slack)))
        m_diveFramingWeight = 0.f;
    if(freeDive) {
        PhysicsRaycastHit hit{};
        // Probe actual world/roofs below the feet; absolute world Y is not height.
        if(world.Raycast({m_fallFeet,{0,-1,0}},2000.f,hit,ignored,
            ToCollisionMask(CollisionLayer::World)) && hit.collision.distance>m_fallCameraHeight) {
            m_fallAge+=dt;
            const auto smooth=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3.f-2.f*v);};
            const float height=smooth((hit.collision.distance-m_fallCameraHeight)/
                (std::max)(1.f,m_fallCameraHeightRange));
            const float speed=smooth((-velocity.y-m_fallCameraSpeed)/
                (std::max)(1.f,m_fallCameraMaxSpeed-m_fallCameraSpeed));
            const float age=smooth((m_fallAge-m_fallCameraDelay)/.4f);
            const float descent=std::clamp(-input.GetMoveY(),0.f,1.f);
            const float intensity = height * speed * age;
            m_diveFramingWeight = (std::max)(m_diveFramingWeight, intensity);
            // Down input reaches the same overhead framing earlier in the descent.
            const float pitch = (std::min)(m_fallCameraPitch,
                (m_fallCameraPitch + m_fallInputPitch * descent) * intensity);
            goal = -DirectX::XMConvertToRadians(pitch);
            m_fallPitchOwned=true;
        } else m_fallAge=0.f;
    } else m_fallAge=0.f;
    // Reuse the single traversal-pitch filter. Bridge/connected/manual/combat
    // own their handoff; no second camera rotation or control heading is added.
    if(m_fallPitchOwned || (wasOwned && m_mode==CameraMode::Normal &&
        !m_bridgeArcOwned && !m_hasCombatFocus && !m_manualCameraActive)) {
        const float time=goal<m_traversalPitchOffset ? m_fallCameraRiseTime : m_fallCameraReturnTime;
        response=2.995732f/(std::max)(.1f,time);
        m_fallPitchOwned=m_fallPitchOwned || std::abs(m_traversalPitchOffset)>.0001f;
    }
}

void ThirdPersonCameraController::UpdateTurnRoll(const DirectX::XMFLOAT3& position,
    const DirectX::XMFLOAT3& velocity, float dt)
{
    if(dt<=0.f) return;
    const float speed=std::hypot(velocity.x,velocity.z);
    const bool allowed=m_turnRollEnabled && m_enableAutomaticFlightAngles &&
        m_mode==CameraMode::Wire && m_hasRollSupport && !m_hasCombatFocus &&
        !m_manualCameraActive && m_manualRotationSuppressionTimer<=0.f && speed>4.f && dt<=.25f;
    float goal=0.f;
    if(allowed) {
        const float heading=std::atan2(velocity.x,velocity.z);
        if(m_hasRollHeading) {
            const float rate=std::clamp(std::remainder(heading-m_lastRollHeading,DirectX::XM_2PI)/dt,
                -DirectX::XM_2PI,DirectX::XM_2PI);
            m_rollTurnRate+=(rate-m_rollTurnRate)*-std::expm1(-dt/.18f);
            float amount=std::clamp((std::abs(DirectX::XMConvertToDegrees(m_rollTurnRate))-m_rollTurnStart)/
                (std::max)(1.f,m_rollTurnRange),0.f,1.f);
            amount=amount*amount*(3.f-2.f*amount);
            const float x=m_rollSupport.x-position.x,y=m_rollSupport.y-position.y,z=m_rollSupport.z-position.z;
            const float length=std::sqrt(x*x+y*y+z*z);
            // Only a line toward the inside strengthens the bank. The line
            // alone never invents a turn or reverses its direction.
            const float side=length>.01f ? (x*velocity.z-z*velocity.x)/(length*speed) : 0.f;
            const float inside=std::clamp(side*(m_rollTurnRate>=0.f?1.f:-1.f),0.f,1.f);
            // A pair of lines can average to dead ahead even in a hard turn.
            // Give actual steering more weight at speed, within the same roll cap.
            const float bank = IsOrdinaryTraversalView() ? m_fastTurnBank * SmoothRange(speed,12.f,32.f) : 0.f;
            const float supportWeight=1.f-m_rollLineInfluence+m_rollLineInfluence*inside;
            amount*=std::lerp(supportWeight,1.f,bank);
            amount*=std::clamp((speed-4.f)/8.f,0.f,1.f);
            goal=-std::copysign(amount*m_wireSettings.maximumRoll,m_rollTurnRate);
        }
        m_lastRollHeading=heading;m_hasRollHeading=true;
    } else {m_hasRollHeading=false;m_rollTurnRate=0.f;}
    // One roll owner, with a smooth return after release, manual control or OFF.
    const float response=std::abs(goal)>std::abs(m_currentRoll) ? m_wireSettings.rollSpeed :
        2.995732f/(std::max)(.1f,m_rollReturnTime);
    m_currentRoll+=(goal-m_currentRoll)*-std::expm1(-response*dt);
}

bool ThirdPersonCameraController::SelectBridgeArcPitch(const DirectX::XMFLOAT3& velocity,
    float& goal, float& response)
{
    m_bridgeFrameTarget=0.f;
    const bool allowed=m_bridgeArcCameraEnabled && m_traversalSteeringActive &&
        !m_hasCombatFocus && !m_manualCameraActive && m_manualRotationSuppressionTimer<=0.f;
    if(!allowed) {
        m_bridgeArcOwned=m_bridgeDescentSeen=false;
        return false;
    }
    if(m_bridgeArcView) {
        m_bridgeArcOwned=true;
        const float planar=std::hypot(velocity.x,velocity.z);
        if(velocity.y< -1.f && planar>4.f) m_bridgeDescentSeen=true;
        // The actual trajectory, not a timed animation, drives the arc. A
        // shallow pass stays subtle and an upward-only catch is not a swing.
        const float angle=std::atan2(velocity.y,(std::max)(4.f,planar));
        const float weight=std::clamp(angle/DirectX::XMConvertToRadians(30.f),-1.f,1.f);
        // Lower the character toward the trough, then lift it on the upswing.
        // Use trajectory phase independently of camera pitch (which can be zero).
        if(m_bridgeDescentSeen)
            m_bridgeFrameTarget=m_bridgeFrameAmount*(weight<0.f ? -1.f-weight : -1.f+2.f*weight);
        goal=DirectX::XMConvertToRadians(weight<0.f ? m_bridgeDownPitch : m_bridgeUpPitch)*
            (m_bridgeDescentSeen ? weight : 0.f);
        response=m_bridgePitchResponse;
        return true;
    }
    m_bridgeDescentSeen=false;
    // Retain the filtered pitch through release, then ease it out. A new
    // non-bridge connection hands ownership to that mode without stacking.
    if(m_bridgeArcOwned && m_mode==CameraMode::Normal) {
        goal=0.f;
        response=2.995732f/(std::max)(.1f,m_bridgeReturnTime);
        if(std::abs(m_traversalPitchOffset)<.0001f) m_bridgeArcOwned=false;
        return true;
    }
    m_bridgeArcOwned=false;
    return false;
}

float ThirdPersonCameraController::UpdateAccelerationDistance(float speed, float existingLag, bool allowed, float dt)
{
    if(dt<=0.f) return 0.f;
    if (!allowed || !m_accelerationCameraEnabled || dt > .25f) {
        m_distanceAcceleration = {};
        m_accelerationDistance = 0.f;
        return 0.f;
    }
    const float goal = m_accelerationDistanceMax * m_distanceAcceleration.Sample(
        speed, m_accelerationStart, m_accelerationRange, .08f, dt);
    // Rise reaches 90% in riseTime; return removes 95% in returnTime.
    const float rate=goal>m_accelerationDistance ? 2.302585f/(std::max)(.01f,m_accelerationRiseTime) :
        2.995732f/(std::max)(.01f,m_accelerationReturnTime);
    m_accelerationDistance+=(goal-m_accelerationDistance)*-std::expm1(-rate*dt);
    return (std::max)(0.f,(std::min)(m_accelerationDistance,m_accelerationDistanceMax)-existingLag);
}

bool ThirdPersonCameraController::HasDedicatedView() const
{
    return m_hasCombatFocus || m_wallKickActive || m_swingLoaded || m_inputOrbitView ||
        m_bridgeArcView || m_bridgeArcOwned ||
        m_diveFramingWeight > 0.f || m_catchFovRemaining > 0.f;
}

bool ThirdPersonCameraController::IsOrdinaryFlightView() const
{
    return m_ordinaryFlight && !m_fallPitchOwned && !HasDedicatedView() &&
        m_flightDiveCredit <= 0.f && m_flightRiseWeight < .01f;
}

float ThirdPersonCameraController::FlightFovRatio(float speed) const
{
    const float base = SmoothRange(speed,m_speedFieldOfViewStart,m_speedFieldOfViewMaximum);
    if (!IsOrdinaryTraversalView() || m_fastFlightRange <= 0.f ||
        m_speedFieldOfViewMaximum <= m_speedFieldOfViewStart) return base;

    // Reserve part of the opening for higher speeds. Only ordinary flight
    // acceleration can open it early, regardless of the distance settings.
    const float extended = SmoothRange(speed,m_speedFieldOfViewStart,
        m_speedFieldOfViewMaximum+m_fastFlightRange);
    const float acceleration = m_flightCameraSettings.speedFov.enabled ? m_flightAcceleration.earlyOpen : 0.f;
    return std::lerp(base,extended,.45f*(1.f-acceleration));
}

float ThirdPersonCameraController::ClimbFramingWeight() const
{
    if (!m_climbViewActive || m_climbLookDegrees <= 0.f || m_manualCameraActive ||
        m_manualRotationSuppressionTimer > 0.f || m_padLookReturnAge >= 0.f ||
        m_returnFromManual || m_recoveringCameraDistance) return 0.f;
    // Actual climb, never the input or the anchor height. A shallow arc at
    // high horizontal speed should still show the street ahead.
    const float planar = std::hypot(m_framingVelocity.x,m_framingVelocity.z);
    const float angle = std::atan2(m_framingVelocity.y,(std::max)(4.f,planar));
    return SmoothRange(m_framingVelocity.y,4.f,16.f) *
        SmoothRange(DirectX::XMConvertToDegrees(angle),6.f,27.f);
}

void ThirdPersonCameraController::UpdateFlightComposition(const DirectX::XMFLOAT3& velocity, float dt)
{
    if (dt <= 0.f) return;
    const bool allowed = m_ordinaryFlight && !m_manualCameraActive && m_manualRotationSuppressionTimer <= 0.f;
    if (allowed && m_flightSideEnabled && std::hypot(velocity.x,velocity.z) > 4.f) {
        const float heading = std::atan2(velocity.x,velocity.z);
        float goal = 0.f;
        if (m_hasFlightHeading) {
            const float rate = std::remainder(heading-m_flightHeading,DirectX::XM_2PI)/dt;
            goal = std::clamp(rate/DirectX::XMConvertToRadians(90.f),-1.f,1.f);
        }
        const float time = std::abs(goal)>std::abs(m_flightSideWeight) ? .25f : m_flightSideReturn;
        m_flightSideWeight += (goal-m_flightSideWeight)*-std::expm1(-3.f*dt/time);
        m_flightHeading = heading;
        m_hasFlightHeading = true;
    } else {
        m_hasFlightHeading = false;
        m_flightSideWeight = 0.f;
    }
    if (m_flightDiveCredit <= 0.f) m_riseConsumed = false;
    m_flightRiseWeight *= std::exp(-3.f*dt/m_flightRiseReturn);
    if (m_flightDiveCredit > 0.f && velocity.y > 0.f && !m_riseConsumed) {
        m_riseConsumed = true;
        if (allowed && m_flightRiseEnabled) m_flightRiseWeight = m_flightDiveCredit;
    }
    if (!allowed || !m_flightRiseEnabled) m_flightRiseWeight = 0.f;
}

void ThirdPersonCameraController::UpdateInputOrbitView(const DirectX::XMFLOAT3& velocity, float dt)
{
    if(dt<=0.f) return;
    const bool active=m_inputOrbitCameraEnabled && m_inputOrbitView && !m_hasCombatFocus &&
        !m_manualCameraActive && m_manualRotationSuppressionTimer<=0.f;
    const float speed=std::hypot(velocity.x,velocity.z);
    float goal=0.f;
    if(active && speed>4.f) {
        const float heading=std::atan2(velocity.x,velocity.z);
        if(m_hasTurnHeading) {
            const float rate=std::clamp(std::remainder(heading-m_lastTurnHeading,DirectX::XM_2PI)/dt,
                -DirectX::XM_2PI,DirectX::XM_2PI);
            m_measuredTurnRate+=(rate-m_measuredTurnRate)*-std::expm1(-dt/.18f);
            const float amount=std::clamp((std::abs(DirectX::XMConvertToDegrees(m_measuredTurnRate))-m_turnViewStart)/
                (std::max)(1.f,m_turnViewRange),0.f,1.f);
            goal=std::copysign(amount*amount*(3.f-2.f*amount),m_measuredTurnRate);
        }
        m_lastTurnHeading=heading;m_hasTurnHeading=true;
    } else { m_hasTurnHeading=false;m_measuredTurnRate=0.f; }
    if(m_manualCameraActive || m_manualRotationSuppressionTimer>0.f || m_hasCombatFocus) {
        m_turnViewWeight=0.f;
    } else {
        m_turnViewWeight+=(goal-m_turnViewWeight)*-std::expm1(-dt/.25f);
    }
}

void ThirdPersonCameraController::ResolveCameraDistance(float idealDistance,
    float safeDistance, bool obstructed, float dt)
{
    if (dt <= 0.f) return;
    const float desired = obstructed ? (std::min)(idealDistance, safeDistance) : idealDistance;
    m_collisionReleaseDelayRemaining = (std::max)(0.f, m_collisionReleaseDelayRemaining-dt);
    if (obstructed) m_recoveringCameraDistance = true;

    if (m_currentDistance < 0.f || desired < m_currentDistance)
    {
        // Safety corrections must be immediate. An unobstructed speed-driven
        // contraction has already been smoothed and must not arm a wall delay.
        m_currentDistance = desired;
        if (obstructed) m_collisionReleaseDelayRemaining = m_collisionReleaseDelay;
    }
    if (!m_recoveringCameraDistance)
    {
        m_currentDistance = idealDistance;
        m_collisionReleaseDelayRemaining = 0.f;
        return;
    }
    if (!obstructed && idealDistance-m_currentDistance <= .001f)
    {
        m_currentDistance = idealDistance;
        m_recoveringCameraDistance = false;
        m_collisionReleaseDelayRemaining = 0.f;
        return;
    }
    if (m_collisionReleaseDelayRemaining <= 0.f &&
        (!obstructed || desired-m_currentDistance > m_collisionDistanceHysteresis))
    {
        const float step = (desired-m_currentDistance) * -std::expm1(-m_returnSpeed*dt);
        m_currentDistance += (std::min)(step, m_maximumReturnSpeed*dt);
    }
}

void ThirdPersonCameraController::SetMouseSensitivity(
    float degreesPerPixel)
{
    if (degreesPerPixel >= 0.0f)
    {
        m_mouseSensitivityDegrees =
            degreesPerPixel;
    }
}

void ThirdPersonCameraController::SetPitchLimits(
    float minimumDegrees,
    float maximumDegrees)
{
    if (minimumDegrees > maximumDegrees)
    {
        return;
    }

    m_minimumPitch =
        DirectX::XMConvertToRadians(
            minimumDegrees);

    m_maximumPitch =
        DirectX::XMConvertToRadians(
            maximumDegrees);

    m_pitch =
        std::clamp(
            m_pitch,
            m_minimumPitch,
            m_maximumPitch);
}

void ThirdPersonCameraController::SetCollisionPadding(
    float padding)
{
    if (padding >= 0.0f)
    {
        m_collisionPadding =
            padding;
    }
}

void ThirdPersonCameraController::SetMinimumDistance(
    float minimumDistance)
{
    if (minimumDistance > 0.0f)
    {
        m_minimumDistance =
            minimumDistance;
    }
}

void ThirdPersonCameraController::SetReturnSpeed(
    float returnSpeed)
{
    if (returnSpeed >= 0.0f)
    {
        m_returnSpeed =
            returnSpeed;
    }
}

void ThirdPersonCameraController::SetLookAheadMaximumSpeed(
    float speed)
{
    if (speed > 0.0f)
    {
        m_lookAheadMaximumSpeed =
            speed;
    }
}

void ThirdPersonCameraController::SetAutoAlignmentMinimumSpeed(
    float speed)
{
    if (speed >= 0.0f)
    {
        m_autoAlignmentMinimumSpeed =
            speed;
    }
}

void ThirdPersonCameraController::SetCollisionRadius(
    float radius)
{
    if (radius >= 0.0f)
    {
        m_collisionRadius =
            radius;
    }
}

void ThirdPersonCameraController::SetDistanceMaximumSpeed(
    float speed)
{
    if (speed > 0.0f)
    {
        m_distanceMaximumSpeed =
            speed;
    }
}

void ThirdPersonCameraController::SetDistanceChangeSpeed(
    float speed)
{
    if (speed >= 0.0f)
    {
        m_distanceChangeSpeed =
            speed;
    }
}

void ThirdPersonCameraController::SetTargetHeightChangeSpeed(
    float speed)
{
    if (speed >= 0.0f)
    {
        m_targetHeightChangeSpeed =
            speed;
    }
}

void ThirdPersonCameraController::Reset(
    float yawDegrees,
    float pitchDegrees)
{
    m_wallKickActive = false;
    m_hasCombatFocus = false;
    m_gamepadFlightLook = false;
    m_pillarView.reset();
    m_padLookReturnAge = -1.f;
    m_combatExitTracking = false;
    m_combatFocus = {};
    m_combatLookBlend = 0;
    ClearSwingAim();
    SetSwingFraming(false,false,{});
    m_bridgeArcView=m_bridgeArcOwned=m_bridgeDescentSeen=false;
    m_normalArcView=m_climbViewActive=false;
    m_flightMotion = {};
    m_updraftAge = -1.f;
    m_flightAcceleration = {};
    m_flightFov = {};
    m_wirePreparation = WireCameraPreparation::None;
    m_wireMotion = {};
    m_appliedPullback = 0.f;
    m_waterLevel.reset();
    m_freeFallAirborne=m_fallPitchOwned=false;m_fallAge=0.f;m_fallFeet={};
    m_diveWireState=DiveWireState::None; m_diveFramingWeight=0.f;
    m_catchFovRemaining = m_catchDistanceRemaining = m_catchDelayRemaining = 0.f;
    m_bridgeFrameTarget=0.f;
    m_distanceAcceleration = {};
    m_distanceFromSwing = false;
    m_accelerationDistance = 0.f;
    m_inputOrbitView=false;m_hasTurnHeading=false;
    m_lastTurnHeading=m_measuredTurnRate=m_turnViewWeight=0.f;
    m_hasFlightHeading=m_riseConsumed=m_ordinaryFlight=false;
    m_flightSideWeight=m_flightRiseWeight=m_flightDiveCredit=0.f;
    m_orbitCompositionActive = false;
    m_compositionYaw = m_compositionPitch = 0;
    m_traversalPitchOffset = 0.0f;
    m_wallKickLookOffset = 0.0f;
    m_mode = CameraMode::Normal;
    m_settings = m_normalSettings;
    m_smoothedVelocity = {};
    m_hasSmoothedVelocity = false;

    m_yaw =
        DirectX::XMConvertToRadians(
            yawDegrees);

    m_pitch =
        DirectX::XMConvertToRadians(
            pitchDegrees);

    // 設定されているPitch範囲内へ収める
    m_pitch =
        std::clamp(
            m_pitch,
            m_minimumPitch,
            m_maximumPitch);

    m_traversalSteeringActive = false;
    m_flightRestPitch = m_pitch;
    m_hasFramingOffset = false;
    m_wallSlideApplied = false;
    m_manualCameraActive = false;
    m_hasManualOrbit = false;
    m_hasLastFramingCenter = false;
    m_manualOrbitUsedPassage = false;
    m_hasDisplayedEye = false;
    m_playerFramingScale = 1.f;
    // The displayed Camera survives a respawn. Keep its pre-cue lens for the
    // next Update so a transient widening never becomes the new tracking FOV.
    m_skimmingCorner = false;
    m_passageRadius = 0.f;
    m_manualLookDelta = {};
    m_returnFromManual = false;
    m_recoveringWallFraming = false;
    m_orbitYawBias = m_orbitPitchBias = m_lookYawBias = m_lookPitchBias = m_manualRoll = 0;
    m_framingCandidate = 0;
    m_framingVelocity = {};
    m_framingHoldRemaining = 0.0f;
    m_characterFullyVisible = false;
    m_steeringYaw = m_yaw;
    m_steeringPitch = m_pitch;

    // 次のUpdateでプレイヤー位置へ即座に合わせる
    m_smoothedTarget =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_hasSmoothedTarget =
        false;

    // カメラ距離を次のUpdateで即座に決め直す
    m_currentDistance =
        -1.0f;
    m_recoveringCameraDistance = false;

    m_smoothedDesiredDistance =
        -1.0f;

    // 注視点の高さを通常状態へ戻す
    m_smoothedTargetHeight =
        m_settings.targetHeight;

    // 手動操作後の自動回転停止状態を解除
    m_manualRotationSuppressionTimer =
        0.0f;

    m_currentLandingVerticalOffset =
        0.0f;

    m_currentLandingPitchOffset =
        0.0f;

    m_collisionReleaseDelayRemaining =
        0.0f;

    // カメラの傾きを水平へ戻す
    m_currentRoll =
        0.0f;
    m_hasRollSupport=m_hasRollHeading=false;
    m_rollTurnRate=m_lastRollHeading=0.f;
    m_rollSupport={};

    m_wireFocusTarget =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_hasWireFocusTarget =
        false;

    m_currentWireFocusBlend =
        0.0f;
}

void ThirdPersonCameraController::
SetWireFocusTarget(
    const DirectX::XMFLOAT3& target)
{
    m_wireFocusTarget =
        target;

    m_hasWireFocusTarget =
        true;
}

void ThirdPersonCameraController::
ClearWireFocusTarget()
{
    m_hasWireFocusTarget =
        false;
}

void ThirdPersonCameraController::
SetWireFocusSettings(
    float maximumOffset,
    float strength,
    float blendSpeed)
{
    m_maximumWireFocusOffset =
        (std::max)(
            maximumOffset,
            0.0f);

    m_wireFocusStrength =
        (std::max)(
            strength,
            0.0f);

    m_wireFocusBlendSpeed =
        (std::max)(
            blendSpeed,
            0.0f);
}

void ThirdPersonCameraController::SetMaximumVerticalLag(
    float distance)
{
    if (distance >= 0.0f)
    {
        m_maximumVerticalLag =
            distance;
    }
}

void ThirdPersonCameraController::SetAutoAlignmentMaximumSpeed(
    float speed)
{
    if (speed > 0.0f)
    {
        m_autoAlignmentMaximumSpeed =
            speed;
    }
}

void ThirdPersonCameraController::SetAutoAlignmentDeadZoneDegrees(
    float degrees)
{
    if (degrees >= 0.0f)
    {
        m_autoAlignmentDeadZone =
            DirectX::XMConvertToRadians(
                degrees);
    }
}

void ThirdPersonCameraController::PlayLandingEffect(
    float downwardSpeed)
{
    if (downwardSpeed <
        m_landingEffectMinimumSpeed)
    {
        return;
    }

    const float speedRange =
        m_landingEffectMaximumSpeed -
        m_landingEffectMinimumSpeed;

    float impactRatio =
        1.0f;

    if (speedRange > 0.000001f)
    {
        impactRatio =
            std::clamp(
                (
                    downwardSpeed -
                    m_landingEffectMinimumSpeed
                    ) /
                speedRange,
                0.0f,
                1.0f);
    }

    // 弱い着地の演出を控えめにする
    impactRatio *=
        impactRatio;

    const float verticalOffset =
        -m_maximumLandingVerticalOffset *
        impactRatio;

    const float pitchOffset =
        m_maximumLandingPitch *
        impactRatio;

    // すでに演出中の場合はより強い衝撃だけを採用する
    m_currentLandingVerticalOffset =
        (std::min)(
            m_currentLandingVerticalOffset,
            verticalOffset);

    m_currentLandingPitchOffset =
        (std::max)(
            m_currentLandingPitchOffset,
            pitchOffset);
}

void ThirdPersonCameraController::SetLandingEffect(
    float minimumSpeed,
    float maximumSpeed,
    float maximumVerticalOffset,
    float maximumPitchDegrees,
    float returnSpeed)
{
    if (minimumSpeed < 0.0f ||
        maximumSpeed <= minimumSpeed ||
        maximumVerticalOffset < 0.0f ||
        maximumPitchDegrees < 0.0f ||
        returnSpeed < 0.0f)
    {
        return;
    }

    m_landingEffectMinimumSpeed =
        minimumSpeed;

    m_landingEffectMaximumSpeed =
        maximumSpeed;

    m_maximumLandingVerticalOffset =
        maximumVerticalOffset;

    m_maximumLandingPitch =
        DirectX::XMConvertToRadians(
            maximumPitchDegrees);

    m_landingEffectReturnSpeed =
        returnSpeed;
}

void ThirdPersonCameraController::SetCollisionReleaseDelay(
    float delay)
{
    if (delay >= 0.0f)
    {
        m_collisionReleaseDelay =
            delay;
    }
}

void ThirdPersonCameraController::SetTraversalSteeringActive(bool active)
{
    if (active && !m_traversalSteeringActive && !m_gamepadFlightLook)
    {
        m_steeringYaw = m_yaw;
        m_steeringPitch = m_pitch;
    }
    if (!active) ClearSwingAim();
    m_traversalSteeringActive = active;
}
DirectX::XMFLOAT3 ThirdPersonCameraController::GetSteeringDirection() const
{
    return { std::sin(m_steeringYaw) * std::cos(m_steeringPitch),
        std::sin(m_steeringPitch), std::cos(m_steeringYaw) * std::cos(m_steeringPitch) };
}

Camera ThirdPersonCameraController::CommitSwingAim(const Camera& view)
{
    m_steeringYaw += m_swingAimOffset;
    ClearSwingAim();
    return BuildControlCamera(view);
}

float ThirdPersonCameraController::SynchronizeSwingSteering()
{
    // Transfer only accumulated swing yaw, never collision/framing offsets.
    // Keep the follow-rate tail so the displayed camera does not stop abruptly.
    const float delta=m_swingAimOffset;
    m_steeringYaw+=delta;
    m_swingAimOffset=0.f;
    return delta;
}

Camera ThirdPersonCameraController::BuildControlCamera(const Camera& view) const
{
    return BuildControlCamera(view, view.GetPosition());
}

Camera ThirdPersonCameraController::BuildControlCamera(const Camera& view, const DirectX::XMFLOAT3& position) const
{
    Camera control = view;
    const auto direction = GetSteeringDirection();
    control.SetPosition(position.x, position.y, position.z);
    control.SetTarget(position.x + direction.x, position.y + direction.y, position.z + direction.z);
    control.SetUpDirection(0, 1, 0);
    return control;
}
void ThirdPersonCameraController::SetCombatFocus(bool active, const DirectX::XMFLOAT3& target)
{
    if (active && !m_hasCombatFocus && !m_traversalSteeringActive)
    {
        m_steeringYaw = m_yaw;
        m_steeringPitch = m_pitch;
    }
    m_hasCombatFocus = active;
    if (active) m_combatFocus = target;
}

// Final display composition. Work on a candidate so individual stages never
// publish a partially composed view. Gameplay direction is built before this pass.
void ThirdPersonCameraController::FinalizeView(Camera& camera,
    const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world,
    ColliderId ignoredColliderId, float dt, float playerScale, float speedCueDegrees)
{
    Camera composed = camera;
    // Frame and check the player with the narrower cruising lens. Only the
    // strongest widening cue is allowed after the safety pass.
    const float reservedFov = ApplyFlightFov(composed, dt);
    const float updraft = UpdateUpdraft(dt);
    speedCueDegrees = (std::max)({speedCueDegrees, m_wireMotion.burst, 8.f * updraft});
    ApplyPlayerFraming(composed, bounds, world, ignoredColliderId, dt, playerScale);
    ApplyFlightMotion(composed, bounds, world, ignoredColliderId, dt, updraft);
    // Safety owns its swept movement and recovery. In clear space this stage
    // preserves the base tracking result, rather than filtering it again.
    ResolveCharacterFraming(composed, bounds, world, ignoredColliderId, dt);
    // 壁の角に入る最初のフレームも、前回の壁回避後の向きから追従する。
    // 最終表示の向きには、この後で重ねる旋回の構図補正がすでに含まれている。
    m_lastFramingForward = composed.GetForwardDirection();
    // Scene framing smooths only its angular offset, never the whole camera.
    ApplySceneComposition(composed, bounds, dt);
    // A bounded handoff from the last manually controlled view. Do not add a
    // global smoothing pass here: it would delay input and invalidate collision.
    ApplyManualReturn(composed, bounds, world, ignoredColliderId, dt);
    // ジャンプは解除演出の一部。加速や張りの画角とは強い方だけを使う。
    const float jumpFov = m_flightCameraSettings.release.jumpFovDegrees * m_flightMotion.swing.Jump();
    speedCueDegrees = (std::max)(speedCueDegrees, jumpFov);
    // 画角を広げるだけなので、安全判定や操作用カメラは元の構図で確定させる。
    if ((speedCueDegrees > 0.f || m_flightFov.burst > 0.f) &&
        m_speedFieldOfViewEnabled && !m_hasCombatFocus && dt > 0.f) {
        const float base = composed.GetFieldOfView();
        const float room = m_maximumFieldOfView - base;
        if (room > 0.f) {
            if (!m_fovBeforeSpeedCue) m_fovBeforeSpeedCue = base;
            // 急降下の画角が開ききるまではそちらを優先。上限付近でも滑らかに強弱を残す。
            const float weight = (1.f - m_diveFramingWeight) * (1.f - SmoothRange(m_catchFovRemaining, 0.f, 8.f));
            const float wire = room * -std::expm1(-speedCueDegrees * weight / room);
            const float acceleration = m_flightFov.Widening(room, reservedFov, weight);
            composed.SetFieldOfView(base + (std::max)(wire, acceleration));
        }
    }
    camera = composed;
    m_lastDisplayedEye = composed.GetPosition();
    m_lastDisplayedForward = composed.GetForwardDirection();
    m_hasDisplayedEye = true;
}

void ThirdPersonCameraController::ApplyManualReturn(Camera& camera,
    const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world,
    ColliderId ignoredColliderId, float dt)
{
    using namespace DirectX;
    if (m_manualCameraActive) m_returnFromManual=false;
    if (!m_returnFromManual || dt<=0.f) return;
    constexpr float duration=.32f;
    const auto center=XMVectorScale(XMVectorAdd(XMLoadFloat3(&bounds.minimum),XMLoadFloat3(&bounds.maximum)),.5f);
    const auto targetEye=camera.GetPosition();
    const float t=std::clamp(m_returnAge/duration,0.f,1.f);
    const float blend=t*t*(3.f-2.f*t);
    const auto eye=XMVectorLerp(XMVectorAdd(center,XMLoadFloat3(&m_returnOffset)),XMLoadFloat3(&targetEye),blend);
    const auto extent=XMVectorReplicate(ActiveCollisionRadius());
    AxisAlignedBoundingBox box{};
    XMStoreFloat3(&box.minimum,XMVectorSubtract(eye,extent));
    XMStoreFloat3(&box.maximum,XMVectorAdd(eye,extent));
    std::vector<ColliderId> overlaps;
    const auto travel=XMVectorSubtract(eye,XMLoadFloat3(&m_lastReturnEye));
    const float length=XMVectorGetX(XMVector3Length(travel));
    XMFLOAT3 direction{};
    float safe=length;
    if (length>.001f) XMStoreFloat3(&direction,XMVectorScale(travel,1.f/length));
    const auto nearest=XMVectorClamp(eye,XMLoadFloat3(&bounds.minimum),XMLoadFloat3(&bounds.maximum));
    world.OverlapAabb(box,overlaps,ignoredColliderId,ToCollisionMask(CollisionLayer::World));
    const auto sight=XMVectorSubtract(center,eye);
    const float sightLength=XMVectorGetX(XMVector3Length(sight));
    XMFLOAT3 point{},sightDir{};
    XMStoreFloat3(&point,eye);
    if (sightLength>.001f) XMStoreFloat3(&sightDir,XMVectorScale(sight,1.f/sightLength));
    PhysicsRaycastHit hit{};
    if (!overlaps.empty() || XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(eye,nearest)))<.35f*.35f ||
        (length>.001f && FindSafeCameraDistance(m_lastReturnEye,direction,length,world,ignoredColliderId,safe)) ||
        (sightLength>.001f && world.Raycast({point,sightDir},sightLength,hit,ignoredColliderId,ToCollisionMask(CollisionLayer::World)))) {
        m_returnFromManual=false;
        return;
    }
    const auto rotation=XMQuaternionSlerp(XMLoadFloat4(&m_returnRotation),
        XMQuaternionRotationMatrix(XMMatrixTranspose(camera.GetViewMatrix())),blend);
    XMFLOAT3 forward{},up{};
    XMStoreFloat3(&forward,XMVector3Rotate(XMVectorSet(0,0,1,0),rotation));
    XMStoreFloat3(&up,XMVector3Rotate(XMVectorSet(0,1,0,0),rotation));
    camera.SetPosition(point.x,point.y,point.z);
    camera.SetTarget(point.x+forward.x,point.y+forward.y,point.z+forward.z);
    camera.SetUpDirection(up.x,up.y,up.z);
    m_lastReturnEye=point;
    if (m_returnAge>0 || m_hasCombatFocus || XMVectorGetX(XMVector3LengthSq(
        XMVectorSubtract(center,XMLoadFloat3(&m_returnCenter))))>.0001f ||
        XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&m_framingVelocity)))>.01f)
        m_returnAge+=dt;
    if (t>=1.f) m_returnFromManual=false;
}

// 離した直後の進路だけを先読みする。支点・操作方向・カメラの衝突位置は動かさない。
float ThirdPersonCameraController::FramePillarExit(const Camera& camera, DirectX::FXMVECTOR center,
    float yaw, float blend, float dt) const
{
    using namespace DirectX;
    const auto& lead = m_pillarExit;
    if (!lead.enabled || !m_pillarView || !m_swingLoaded || !m_enableAutomaticFlightAngles ||
        m_bridgeArcView || m_bridgeArcOwned || m_wallKickActive || !CanFrameWireCues() ||
        m_swingYawRate <= 0.f || lead.strength <= 0.f || lead.maxDegrees <= 0.f) return yaw;

    const float speed = std::hypot(m_framingVelocity.x, m_framingVelocity.z);
    if (speed <= 4.f) return yaw;
    const float turn = m_inputOrbitView ? std::abs(m_turnViewWeight) :
        SmoothRange(XMConvertToDegrees(std::abs(m_pillarTurnRate)), m_turnViewStart, m_turnViewStart + m_turnViewRange);
    const float distance = (std::min)(speed * lead.seconds, lead.maxDistance);
    const float weight = lead.strength * turn * SmoothRange(distance, 0.f, 3.f);
    if (weight <= 0.f) return yaw;

    // 実速度を接線として使う。上昇・下降の構図は従来のピッチに任せる。
    const auto velocity = XMLoadFloat3(&m_framingVelocity);
    const auto ahead = XMVectorAdd(center, XMVectorScale(velocity, distance / speed));
    const auto view = camera.GetViewMatrix();
    const auto point = XMVector3TransformCoord(ahead, view);
    const auto tangent = XMVector3TransformNormal(velocity, view);
    if (XMVectorGetZ(point) <= .01f || XMVectorGetZ(tangent) <= 0.f) return yaw;

    // 手前の予測点と遠方の進行方向の中間が画面中央に収まる間は追わない。
    // 接線を越えて手前の点に振り戻さないよう、進行方向までの角度でも制限する。
    const float nearAngle = std::atan2(XMVectorGetX(point), XMVectorGetZ(point)) - yaw;
    const float heading = std::atan2(XMVectorGetX(tangent), XMVectorGetZ(tangent)) - yaw;
    const float error = .5f * (nearAngle + heading);
    const float horizontalScale = XMVectorGetX(camera.GetProjectionMatrix().r[0]);
    const float margin = std::atan(.025f / horizontalScale);
    if (std::abs(error) <= margin || error * heading <= 0.f) return yaw;
    // 同じ構図補間に収める。毎フレーム上限角を丸ごと足すと補正が累積する。
    const float response = -std::expm1(-dt / lead.responseSeconds);
    const float desired = (std::min)(std::abs(error) - margin, std::abs(heading));
    const float step = (std::min)(desired * response * weight, XMConvertToRadians(lead.maxDegrees) * blend);
    const float limit = XMConvertToRadians(10.f);
    return std::clamp(yaw + std::copysign(step, error), -limit, limit);
}

void ThirdPersonCameraController::ApplySceneComposition(Camera& camera,
    const AxisAlignedBoundingBox& bounds, float dt)
{
    using namespace DirectX;
    // One final composition stage; collision/framing and manual input own priority.
    if (dt <= 0) return;
    if (m_manualCameraActive || m_manualRotationSuppressionTimer > 0)
    { m_compositionYaw = m_compositionPitch = 0; return; }
    const bool active = m_enableOrbitComposition && m_orbitCompositionActive && m_hasCombatFocus;
    const auto project = [](const Camera& view, XMVECTOR point, XMFLOAT3& ndc)
    {
        XMFLOAT4 clip{};
        XMStoreFloat4(&clip, XMVector4Transform(point, view.GetViewMatrix()*view.GetProjectionMatrix()));
        if (clip.w <= .001f) return false;
        ndc = {clip.x/clip.w,clip.y/clip.w,clip.z/clip.w};
        return ndc.z >= 0 && ndc.z <= 1;
    };
    const auto center = XMVectorScale(XMVectorAdd(XMLoadFloat3(&bounds.minimum),XMLoadFloat3(&bounds.maximum)),.5f);
    // Keep both subjects in view even when the full-body solver returns early.
    // This changes only look direction; collision-safe eye position is retained.
    if (m_hasCombatFocus && m_orbitCompositionActive)
    {
        const auto eye = camera.GetPosition();
        const auto fromEye = XMLoadFloat3(&eye);
        auto playerRay = XMVectorSubtract(center,fromEye);
        auto enemyRay = XMVectorSubtract(XMLoadFloat3(&m_combatFocus),fromEye);
        if (XMVectorGetX(XMVector3LengthSq(playerRay))>.01f && XMVectorGetX(XMVector3LengthSq(enemyRay))>.01f)
        {
            auto direction=XMVectorAdd(XMVector3Normalize(playerRay),XMVector3Normalize(enemyRay));
            if(XMVectorGetX(XMVector3LengthSq(direction))>.01f)
            {
                XMFLOAT3 d{}; XMStoreFloat3(&d,XMVector3Normalize(direction));
                Camera pair=camera;
                pair.SetTarget(eye.x+d.x,eye.y+d.y,eye.z+d.z);
                bool visible=true;
                for(int corner=0;corner<8;++corner)
                {
                    XMFLOAT3 p{};
                    visible &= project(pair,XMVectorSet((corner&1)?bounds.maximum.x:bounds.minimum.x,
                        (corner&2)?bounds.maximum.y:bounds.minimum.y,(corner&4)?bounds.maximum.z:bounds.minimum.z,1),p)
                        && std::abs(p.x)<.9f && std::abs(p.y)<.9f;
                }
                XMFLOAT3 enemy{};
                visible &= project(pair,XMVectorSet(m_combatFocus.x,m_combatFocus.y,m_combatFocus.z,1),enemy)
                    && std::abs(enemy.x)<.9f && std::abs(enemy.y)<.9f;
                if(visible) camera=pair;
            }
        }
    }
    const bool rearSwing = PreferRearSwingView();
    if(m_hasFramingOffset && !rearSwing) { m_compositionYaw=m_compositionPitch=0; return; }
    XMFLOAT3 player{};
    float goalYaw=0,goalPitch=0;
    if (active && project(camera,XMVectorSetW(center,1),player))
    {
        XMFLOAT4X4 projection{}; XMStoreFloat4x4(&projection,camera.GetProjectionMatrix());
        // Left lower third, with a generous dead zone rather than a fixed crosshair.
        const float xError = player.x-std::clamp(player.x,-.43f,-.23f);
        const float yError = player.y-std::clamp(player.y,-.43f,-.23f);
        const float limit=XMConvertToRadians(10.f);
        goalYaw=std::clamp(std::atan(xError/projection._11),-limit,limit);
        goalPitch=std::clamp(std::atan(yError/projection._22),-limit,limit);
    }
    else if (rearSwing && project(camera,XMVectorSetW(center,1),player))
    {
        XMFLOAT4X4 projection{};
        XMStoreFloat4x4(&projection,camera.GetProjectionMatrix());
        // NDC -0.2 places the body centre 60% down the screen.
        const float arcOffset = m_bridgeArcOwned && m_bridgeDescentSeen ? m_bridgeFrameTarget : 0.f;
        const float turn = m_inputOrbitView && m_inputOrbitCameraEnabled ? m_turnViewWeight : 0.f;
        // Leave a little room on the inside of the bend while keeping the
        // release tangent near the centre of the screen.
        const float x = -.4f * m_turnViewHorizontal * turn;
        const float y = 1.f - .02f * m_rearSwingHeightPercent + std::clamp(arcOffset,-.06f,.06f)
            - .16f * m_turnViewVertical * std::abs(turn);
        if (std::abs(x) > .001f) {
            const float xError = player.x - std::clamp(player.x,x-.08f,x+.08f);
            goalYaw = std::clamp(std::atan(xError/projection._11),-XMConvertToRadians(10.f),XMConvertToRadians(10.f))
                * std::abs(turn);
        }
        const float yError = player.y - std::clamp(player.y,y-.06f,y+.06f);
        const float pitchLimit = XMConvertToRadians(8.f + 2.f * std::abs(turn));
        goalPitch = std::clamp(std::atan(yError/projection._22),-pitchLimit,pitchLimit);
    }
    // Ordinary wire arcs share the same composition owner. Bridge and turn
    // composition win; horizontal cruising/free flight never starts this effect.
    else if(!m_hasCombatFocus && !m_bridgeArcView && !m_bridgeArcOwned &&
        m_normalArcCameraEnabled && m_normalArcView && m_mode==CameraMode::Wire &&
        m_normalArcFrameAmount>0.f && project(camera,XMVectorSetW(center,1),player))
    {
        const float planar=std::hypot(m_framingVelocity.x,m_framingVelocity.z);
        const float arc=std::clamp(std::atan2(m_framingVelocity.y,(std::max)(4.f,planar))/
            XMConvertToRadians(30.f),-1.f,1.f);
        const float y=m_normalArcFrameAmount*(arc<0.f ? -1.f-arc : -1.f+2.f*arc);
        XMFLOAT4X4 projection{};XMStoreFloat4x4(&projection,camera.GetProjectionMatrix());
        goalPitch=std::clamp(std::atan((player.y-std::clamp(player.y,y-.04f,y+.04f))/projection._22),
            -XMConvertToRadians(3.f),XMConvertToRadians(3.f));
    }
    float climb = 0.f;
    if (m_ordinaryFlight && !rearSwing && !m_hasCombatFocus && !m_bridgeArcOwned) {
        XMFLOAT4X4 projection{};
        XMStoreFloat4x4(&projection,camera.GetProjectionMatrix());
        goalYaw += std::atan(m_flightSideAmount*m_flightSideWeight/projection._11);
        goalPitch -= std::atan(m_flightRiseAmount*m_flightRiseWeight/projection._22);
        climb = ClimbFramingWeight();
        if (climb > 0.f && project(camera,XMVectorSetW(center,1),player)) {
            // Aim near the lower third to expose the next roof.
            // Replace the arc goal gradually instead of applying a second rotation.
            const float headroom = std::atan(player.y/projection._22) + std::atan(.37f/projection._22);
            const float look = std::clamp(headroom,0.f,XMConvertToRadians(m_climbLookDegrees));
            goalPitch = std::lerp(goalPitch,(std::max)(goalPitch,look),climb);
        }
    }
    const float blend=1-std::exp(-3.f*dt);
    float yaw = m_compositionYaw + (goalYaw - m_compositionYaw) * blend;
    if (rearSwing) yaw = FramePillarExit(camera, center, yaw, blend, dt);
    const float pitchBlend = climb > 0.f && goalPitch > m_compositionPitch ?
        -std::expm1(-(3.f+4.f*climb)*dt) : blend;
    const float pitch=m_compositionPitch+(goalPitch-m_compositionPitch)*pitchBlend;
    const auto forward = camera.GetForwardDirection();
    const auto eye = camera.GetPosition();
    const float baseYaw = std::atan2(forward.x, forward.z);
    const float basePitch = std::asin(std::clamp(forward.y, -1.f, 1.f));
    // 壁回避で既に急角度になっている場合は、上限までの差を構図補正に含めない。
    const float pitchLimit = (std::max)(1.4f, std::abs(basePitch));
    const float pitchDelta = std::clamp(basePitch + pitch, -pitchLimit, pitchLimit) - basePitch;
    const auto rotated = [&](float weight) {
        Camera view = camera;
        const float viewYaw = baseYaw + yaw * weight;
        const float viewPitch = basePitch + pitchDelta * weight;
        view.SetTarget(eye.x + std::sin(viewYaw) * std::cos(viewPitch),
                       eye.y + std::sin(viewPitch),
                       eye.z + std::cos(viewYaw) * std::cos(viewPitch));
        return view;
    };
    const auto fits = [&](const Camera& view) {
        if (!BodyFitsInView(view, bounds)) return false;
        if (!active) return true;
        XMFLOAT3 enemy{};
        return project(view, XMVectorSet(m_combatFocus.x,m_combatFocus.y,m_combatFocus.z,1), enemy)
            && std::abs(enemy.x) <= .85f && std::abs(enemy.y) <= .85f;
    };

    // 壁回避で決まった視点位置は固定し、全身が収まるところまで角度だけを戻す。
    Camera candidate = rotated(1.f);
    float applied = 1.f;
    if (!fits(candidate)) {
        candidate = camera;
        applied = 0.f;
        if (fits(camera)) {
            float high = 1.f;
            for (int i = 0; i < 7; ++i) {
                const float mid = (applied + high) * .5f;
                const Camera trial = rotated(mid);
                if (fits(trial)) {
                    applied = mid;
                    candidate = trial;
                } else {
                    high = mid;
                }
            }
        }
    }
    // 制限前の角度を残すと壁を抜けた瞬間に構図が跳ねる。
    camera = candidate;
    m_compositionYaw = yaw * applied;
    m_compositionPitch = pitchDelta * applied;
}

namespace
{
using namespace DirectX;

bool BodyFitsInView(const Camera& camera, const AxisAlignedBoundingBox& bounds)
{
    const auto matrix = camera.GetViewMatrix() * camera.GetProjectionMatrix();
    for (int corner = 0; corner < 8; ++corner)
    {
        const auto point = XMVectorSet(
            (corner & 1) ? bounds.maximum.x : bounds.minimum.x,
            (corner & 2) ? bounds.maximum.y : bounds.minimum.y,
            (corner & 4) ? bounds.maximum.z : bounds.minimum.z, 1);
        XMFLOAT4 clip{};
        XMStoreFloat4(&clip, XMVector4Transform(point, matrix));
        if (clip.w <= .001f || clip.z < 0 || clip.z > clip.w ||
            std::abs(clip.x) > clip.w * .9f || std::abs(clip.y) > clip.w * .9f) return false;
    }
    return true;
}

// A close stance can put the feet outside the frame before a wall is involved.
// Try to keep the feet visible by adjusting the ground aim, then limit the zoom.
// This only shortens the proposed travel, before the final swept collision test.
XMFLOAT3 FitNearCamera(const Camera& camera, const AxisAlignedBoundingBox& bounds,
    FXMVECTOR center, FXMVECTOR offset, float radius, bool recenter, float& extra)
{
    const auto forward = camera.GetForwardDirection();
    const auto fit = [&](float shift, float aimBlend) {
        const float distance = radius + shift;
        const auto position = XMVectorAdd(center, XMVectorScale(offset, distance / radius));
        const auto focus = XMVectorLerp(XMVectorAdd(position, XMVectorScale(XMLoadFloat3(&forward), distance)),
                                        center, aimBlend);
        Camera candidate = camera;
        XMFLOAT3 p{}, target{};
        XMStoreFloat3(&p, position);
        XMStoreFloat3(&target, focus);
        candidate.SetPosition(p.x,p.y,p.z);
        candidate.SetTarget(target.x,target.y,target.z);
        return candidate;
    };
    if (BodyFitsInView(fit(extra,0.f),bounds) || !BodyFitsInView(camera,bounds)) return forward;
    const auto firstFit = [](float low, float high, auto fits) {
        for (int i=0;i<7;++i) {
            const float mid = (low+high)*.5f;
            if (fits(mid)) high = mid;
            else low = mid;
        }
        return high;
    };
    const float maxBlend = recenter ? 1.f : 0.f;
    if (!BodyFitsInView(fit(extra,maxBlend),bounds))
        extra = firstFit(extra, 0.f, [&](float d) { return BodyFitsInView(fit(d,maxBlend),bounds); });
    if (!recenter) return forward;
    const float blend = firstFit(0.f, 1.f, [&](float b) { return BodyFitsInView(fit(extra,b),bounds); });
    return fit(extra,blend).GetForwardDirection();
}

bool BodySightClear(const XMFLOAT3& eye, const AxisAlignedBoundingBox& bounds,
    const PhysicsWorld& world, ColliderId ignoredColliderId)
{
    const float x = (bounds.minimum.x + bounds.maximum.x) * .5f;
    const float z = (bounds.minimum.z + bounds.maximum.z) * .5f;
    for (float fraction : {.1f, .5f, .9f})
    {
        const float y = bounds.minimum.y + (bounds.maximum.y - bounds.minimum.y) * fraction;
        const auto point = XMVectorSet(x, y, z, 0);
        const auto delta = XMVectorSubtract(point, XMLoadFloat3(&eye));
        const float length = XMVectorGetX(XMVector3Length(delta));
        if (length < .001f) return false;
        Ray ray{};
        ray.origin = eye;
        XMStoreFloat3(&ray.direction, XMVectorScale(delta, 1.f / length));
        PhysicsRaycastHit hit{};
        if (world.Raycast(ray, length, hit, ignoredColliderId, ToCollisionMask(CollisionLayer::World))) return false;
    }
    return true;
}

XMVECTOR OrbitForward(float yaw, float pitch)
{
    return XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch), 0);
}

void AimManualView(Camera& camera, const XMFLOAT3& eye, float yaw, float pitch, float roll)
{
    const auto forward = OrbitForward(yaw, pitch);
    const auto right = XMVectorSet(std::cos(yaw), 0, -std::sin(yaw), 0);
    const auto up = XMVectorAdd(XMVectorScale(XMVector3Cross(forward, right), std::cos(roll)),
        XMVectorScale(right, std::sin(roll)));
    XMFLOAT3 direction{}, viewUp{};
    XMStoreFloat3(&direction, forward);
    XMStoreFloat3(&viewUp, up);
    camera.SetPosition(eye.x, eye.y, eye.z);
    camera.SetTarget(eye.x + direction.x, eye.y + direction.y, eye.z + direction.z);
    camera.SetUpDirection(viewUp.x, viewUp.y, viewUp.z);
}
}

void ThirdPersonCameraController::OnWireRelease(const DirectX::XMFLOAT3& velocity, float jumpStrength)
{
    // Input is processed after FinalizeView. This is the sampled pre-release load,
    // so letting go in the ground preparation or before tension gives no kick.
    if (m_diveWireState != DiveWireState::Pulling || m_manualCameraActive || m_returnFromManual ||
        m_padLookReturnAge >= 0.f || m_manualRotationSuppressionTimer > 0.f ||
        m_hasCombatFocus || m_wallKickActive || m_recoveringCameraDistance ||
        m_hasFramingOffset || m_skimmingCorner || m_passageRadius > 0.f) return;
    m_flightMotion.swing.Release(m_flightCameraSettings, std::hypot(velocity.x, velocity.y, velocity.z), jumpStrength);
}

bool ThirdPersonCameraController::HasClearFlightView() const
{
    return !m_recoveringCameraDistance && !m_recoveringWallFraming && !m_hasFramingOffset &&
        !m_skimmingCorner && m_passageRadius <= 0.f;
}

bool ThirdPersonCameraController::CanFrameWireCues() const
{
    return !m_frameAscent && m_catchDistanceRemaining <= 0.f && m_catchDelayRemaining <= 0.f &&
        !m_manualCameraActive && !m_returnFromManual && m_padLookReturnAge < 0.f &&
        m_manualRotationSuppressionTimer <= 0.f && HasClearFlightView();
}

bool ThirdPersonCameraController::CanApplyFlightMotion() const
{
    return IsOrdinaryFlightView() && (m_traversalSteeringActive || m_freeFallAirborne) && CanFrameWireCues();
}

void ThirdPersonCameraController::UpdateFlightCues(float totalSpeed, float dt)
{
    const bool ordinary = CanApplyFlightMotion();
    const bool groundAllowed = CanFrameWireCues() && !m_fallPitchOwned && !HasDedicatedView();
    m_wireMotion.Update(m_flightCameraSettings, m_wirePreparation, groundAllowed, ordinary, dt);
    const float speed = std::hypot(m_framingVelocity.x, m_framingVelocity.z);
    // Keep room for the forward surge through a normal downswing. Preserve
    // the open view on climbs and let the dedicated dive own steep drops.
    const float vy = m_framingVelocity.y;
    const float level = 1.f - SmoothRange(std::abs(vy), 3.f, 12.f);
    const float traversal = vy < 0.f ? 1.f - SmoothRange(-vy, 18.f, 30.f) : level;
    const float speedWeight = SmoothRange(speed, m_speedFieldOfViewStart, m_speedFieldOfViewMaximum);
    const bool active = ordinary && traversal > 0.f && m_wireMotion.burst == 0.f;
    const auto& settings = m_flightCameraSettings.speedFov;
    if (active) {
        m_flightAcceleration.Update(m_flightCameraSettings.acceleration, totalSpeed, speed,
                                    level * speedWeight, traversal * speedWeight, dt);
    } else {
        m_flightAcceleration = {};
    }
    m_flightFov.Update(settings, {
        .ordinary = active && m_speedFieldOfViewEnabled,
        .cruiseWeight = traversal * SmoothRange(speed, m_speedFieldOfViewStart, m_speedFieldOfViewMaximum + m_fastFlightRange),
        .accelerationWeight = m_flightAcceleration.strength
    }, dt);
}

float ThirdPersonCameraController::ApplyFlightFov(Camera& camera, float dt)
{
    if (dt <= 0.f) return 0.f;
    const float base = camera.GetFieldOfView();
    const float available = (std::max)(0.f, base - m_wireSettings.fieldOfView);
    const float reserve = (std::min)(m_flightFov.reserve, .45f * available);
    const float narrow = m_speedFieldOfViewEnabled ? m_wireMotion.narrow : 0.f;
    const float reduction = (std::min)(base - 40.f, reserve + narrow);
    if (reduction > 0.f) {
        m_fovBeforeSpeedCue = base;
        camera.SetFieldOfView(base - reduction);
    }
    return std::clamp(reduction, 0.f, reserve);
}

void ThirdPersonCameraController::UpdateStreetExit(const AxisAlignedBoundingBox& bounds,
    const PhysicsWorld& world, ColliderId ignored, float speed, bool ordinary, float dt)
{
    auto& street = m_flightMotion.street;
    const auto& settings = m_flightCameraSettings.street;
    const bool allowed = ordinary && settings.enabled && speed >= settings.startSpeed &&
        std::abs(m_framingVelocity.y) < 12.f && m_flightMotion.swing.Pitch() < .01f;
    street.sampleIn -= dt;
    if (allowed && street.exitAge < 0.f && street.sampleIn <= 0.f) {
        street.sampleIn = .05f;
        // Lateral probes follow the flight path, independent of camera lag or look input.
        const float x = m_framingVelocity.x / speed, z = m_framingVelocity.z / speed;
        const DirectX::XMFLOAT3 center{(bounds.minimum.x + bounds.maximum.x) * .5f,
            (bounds.minimum.y + bounds.maximum.y) * .5f, (bounds.minimum.z + bounds.maximum.z) * .5f};
        const auto building = [&](float side, float ahead) {
            const DirectX::XMFLOAT3 from{center.x + x * ahead, center.y, center.z + z * ahead};
            PhysicsRaycastHit hit{};
            return world.Raycast({from, {side * z, 0, -side * x}}, settings.sideRange, hit, ignored,
                ToCollisionMask(CollisionLayer::World));
        };
        // The avenue has 20 m gaps. Once inside it, check for the next facade
        // before treating a gap on either side as the start of the plaza/canal.
        const auto lined = [&](float side) {
            return building(side, 0.f) || (street.armed && building(side, 24.f));
        };
        street.enclosed = lined(-1.f) && lined(1.f);
    }
    street.Update(settings, allowed, dt);
}

float ThirdPersonCameraController::UpdateUpdraft(float dt)
{
    if (m_updraftAge < 0.f || dt <= 0.f) return 0.f;
    // A dive can still be easing out when a fan reverses the descent. Its
    // remaining pitch blends out in ApplyFlightMotion, without delaying entry.
    constexpr float rise = .15f, fall = .53f;
    m_updraftAge += dt;
    if (m_updraftAge >= rise + fall || dt > .25f || m_framingVelocity.y <= 0.f ||
        !m_ordinaryFlight || HasDedicatedView() || !CanFrameWireCues()) {
        m_updraftAge = -1.f;
        return 0.f;
    }
    return FlightCameraDetail::Pulse(m_updraftAge, rise, fall);
}

void ThirdPersonCameraController::ApplyFlightMotion(Camera& camera, const AxisAlignedBoundingBox& bounds,
    const PhysicsWorld& world, ColliderId ignored, float dt, float updraft)
{
    using namespace DirectX;
    if (dt <= 0.f) return;
    // Manual orbit already captured the displayed pose. Its own return owns the handoff.
    if (m_manualCameraActive || m_returnFromManual || m_padLookReturnAge >= 0.f ||
        m_manualRotationSuppressionTimer > 0.f || dt > .25f) {
        m_flightMotion = {};
        return;
    }
    const bool clear = HasClearFlightView();
    if (m_hasCombatFocus || m_wallKickActive) m_flightMotion.dive = 0.f;
    const float dive = m_flightMotion.dive;
    const bool ordinary = CanApplyFlightMotion();
    const float speed = std::hypot(m_framingVelocity.x, m_framingVelocity.z);
    const auto& settings = m_flightCameraSettings;
    const bool high = ordinary && settings.altitude.enabled && std::abs(m_framingVelocity.y) < 12.f;
    const bool low = ordinary && settings.skim.enabled && speed > settings.skim.startSpeed;
    float height = settings.skim.height;
    if (high || low) {
        // Use the closest roof/ground under the rendered feet. Water has no collider.
        const float range = (std::max)(high ? settings.altitude.startHeight + settings.altitude.heightRange : 0.f,
                                       low ? settings.skim.height : 0.f);
        const XMFLOAT3 feet{(bounds.minimum.x + bounds.maximum.x) * .5f, bounds.minimum.y,
                           (bounds.minimum.z + bounds.maximum.z) * .5f};
        PhysicsRaycastHit surface{};
        height = world.Raycast({feet, {0,-1,0}}, range, surface, ignored, ToCollisionMask(CollisionLayer::World))
            ? surface.collision.distance : range;
        if (m_waterLevel) height = (std::min)(height, feet.y - *m_waterLevel);
    }
    m_flightMotion.Update(settings, speed, m_framingVelocity.y, height, ordinary, dt);
    auto& surge = m_flightMotion.surge;
    if (!clear) surge.Block();
    else surge.Update(settings.surge, m_flightAcceleration.strength, m_flightAcceleration.Active(), dt);
    auto& swing = m_flightMotion.swing;
    // Bridge pitch can still be returning when the player flies over the crest.
    // A pillar may trigger the release pullback but never arms a vertical arc.
    const bool active = clear && !m_wallKickActive && !m_hasCombatFocus &&
        (m_freeFallAirborne || m_diveWireState != DiveWireState::None);
    if (active) {
        swing.Update(settings, {
            .freeFlight = m_freeFallAirborne,
            .diving = m_fallPitchOwned || m_diveFramingWeight > 0.f,
            .pulling = m_diveWireState == DiveWireState::Pulling,
            .swinging = !m_inputOrbitView && m_pillarTurnRate == 0.f && (m_ordinaryFlight || m_bridgeArcView),
            .hasDescended = m_bridgeDescentSeen || m_frameAscent || m_flightDiveCredit > 0.f,
            .horizontalSpeed = speed, .verticalSpeed = m_framingVelocity.y
        }, dt);
    } else swing = {};
    UpdateStreetExit(bounds, world, ignored, speed, ordinary, dt);
    auto& street = m_flightMotion.street;
    const float cruise = m_flightMotion.cruise;
    const float altitude = m_flightMotion.altitude;
    const float lag = settings.apex.lag * swing.Lag();
    const float release = (std::max)(settings.release.pullback * swing.Pullback(),
                                    settings.release.jumpPullback * swing.Jump());
    const float tilt = (std::max)(settings.altitude.pitchDegrees * altitude, settings.apex.pitchDegrees * swing.Pitch());
    const float skim = m_flightMotion.skim * (1.f - (std::max)(altitude, swing.Pitch()));
    const auto eye = camera.GetPosition();
    const auto forward = camera.GetForwardDirection();
    const auto up = camera.GetUpDirection();
    const auto center = XMVectorScale(XMVectorAdd(XMLoadFloat3(&bounds.minimum), XMLoadFloat3(&bounds.maximum)), .5f);
    const auto offset = XMVectorSubtract(XMLoadFloat3(&eye), center);
    const float radius = XMVectorGetX(XMVector3Length(offset));
    if (radius < 1.f) return;
    const float lastRadius = m_hasDisplayedEye && m_hasLastFramingCenter ?
        XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&m_lastDisplayedEye),
                                                   XMLoadFloat3(&m_lastFramingCenter)))) : radius;
    const float ground = m_wireMotion.Approach(settings.takeoff, radius, lastRadius, dt);
    const float nearDistance = (std::max)({ground, settings.skim.approach * skim, street.approach});
    // All transient distance cues share one budget before the collision sweep.
    const float accent = (std::max)({release, m_wireMotion.lag, street.pullback * (1.f - skim), surge.distance});
    if (cruise == 0.f && tilt == 0.f && lag == 0.f && accent == 0.f && skim == 0.f &&
        nearDistance == 0.f && dive == 0.f && updraft == 0.f) return;
    // The acceleration kick already supplies some or all of the requested pullback.
    const float pullback = (std::max)(0.f, settings.cruise.pullback * cruise + accent - m_appliedPullback / m_playerFramingScale);
    const float approach = (std::min)(nearDistance, (std::max)(0.f, radius - m_minimumDistance));
    float extra = pullback - approach;
    const auto framedForward = extra < 0.f && (ground > 0.f || street.approach > 0.f) ?
        FitNearCamera(camera, bounds, center, offset, radius, ground > 0.f, extra) : forward;
    const float pitch = std::asin(std::clamp(forward.y, -1.f, 1.f));
    const float level = (std::min)(XMConvertToRadians(settings.skim.levelDegrees * skim), (std::max)(0.f, -pitch));
    const float lift = (std::min)(XMConvertToRadians(11.f * updraft), (std::max)(0.f, m_maximumPitch - pitch));
    const float down = (std::min)(XMConvertToRadians(tilt),
        (std::max)(0.f, pitch - m_minimumPitch)) - (std::max)(level, lift);
    const auto axis = XMVector3Normalize(XMVector3Cross(XMVectorSet(0,1,0,0), XMLoadFloat3(&forward)));
    const auto orbit = XMMatrixRotationAxis(axis, down);
    const float drop = (std::max)(lag + settings.skim.drop * skim, .42f * updraft);
    const auto pivot = XMVectorSubtract(center, XMVectorSet(0,drop,0,0));
    auto desired = XMVectorAdd(pivot, XMVector3TransformNormal(
        XMVectorScale(offset, 1.f + extra / radius), orbit));
    auto viewRotation = orbit;
    if (dive > 0.f) {
        // 操作と射出の基準は確定済み。追従遅れを含む眼点をさらに回すと
        // 真上を越えるため、胴体中心と表示の方位から足側の目標を直接求める。
        const float lookDown = XMConvertToRadians(settings.dive.pitchDegrees);
        const auto eyeRotation = XMMatrixRotationAxis(axis, pitch + lookDown + XMConvertToRadians(6.f));
        const auto behind = XMVector3TransformNormal(XMVectorNegate(XMLoadFloat3(&forward)), eyeRotation);
        const auto fromBody = XMVectorSubtract(desired, center);
        const float current = XMVectorGetX(XMVector3Length(fromBody));
        const float distance = std::lerp(current, (std::max)(m_minimumDistance, settings.dive.distance), dive);
        const auto direction = XMVector3Normalize(XMVectorLerp(XMVector3Normalize(fromBody), behind, dive));
        desired = XMVectorAdd(center, XMVectorScale(direction, distance));
        // 視線より6度だけ上から狙い、キャラの先に落下先を残す。
        viewRotation = XMMatrixRotationAxis(axis, std::lerp(down, pitch + lookDown, dive));
    }
    // 急降下時の通常視点は屋上の向こう側に残る場合がある。
    // 画面には映らない通常視点から横切らず、実際に表示した眼点から判定する。
    const auto& sweepEye = dive > 0.f && m_hasDisplayedEye ? m_lastDisplayedEye : eye;
    const auto travel = XMVectorSubtract(desired, XMLoadFloat3(&sweepEye));
    const float length = XMVectorGetX(XMVector3Length(travel));
    float weight = 1.f;
    if (length > .001f) {
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, XMVectorScale(travel, 1.f / length));
        float safe = length;
        if (FindSafeCameraDistance(sweepEye, direction, length, world, ignored, safe))
            weight = std::clamp(safe / length, 0.f, 1.f);
        // The canal is not a solid collider. Limit the same swept move to the waterline.
        const float descent = -XMVectorGetY(travel);
        if ((skim > 0.f || updraft > 0.f) && m_waterLevel && descent > .001f) {
            const float clearance = (std::max)(0.f, sweepEye.y - *m_waterLevel - ActiveCollisionRadius());
            weight = (std::min)(weight, clearance / descent);
        }
        if (weight < 1.f) {
            // Do not release a stored zoom as soon as a wall clears.
            m_flightMotion.cruise *= weight;
            m_flightMotion.skim *= weight;
            m_flightMotion.altitude *= weight;
            m_flightMotion.dive *= weight;
            m_updraftAge = -1.f;
            surge.Block(weight);
            street = {};
            swing = {};
        }
    }
    const auto position = XMVectorMultiplyAdd(travel, XMVectorReplicate(weight), XMLoadFloat3(&sweepEye));
    // Lead the actual path a little. Leave sharp turns to the existing side framing.
    const auto planar = XMVectorSet(m_smoothedVelocity.x, 0, m_smoothedVelocity.z, 0);
    const auto heading = XMVector3Normalize(planar);
    const float alignment = XMVectorGetX(XMVector3Dot(heading, XMLoadFloat3(&forward)));
    const float lead = settings.cruise.lookAhead * cruise * SmoothRange(alignment, .80f, .96f);
    const auto aim = XMVectorAdd(XMLoadFloat3(&framedForward), XMVectorScale(heading, lead / (radius + extra)));
    const auto rotated = XMVector3Normalize(XMVector3TransformNormal(aim, viewRotation));
    const auto sight = XMVector3Normalize(XMVectorLerp(XMLoadFloat3(&forward), rotated, weight));
    const auto viewUp = XMVectorLerp(XMLoadFloat3(&up), XMVector3TransformNormal(XMLoadFloat3(&up), viewRotation), weight);
    XMFLOAT3 p{}, target{}, u{};
    XMStoreFloat3(&p, position);
    XMStoreFloat3(&target, XMVectorAdd(position, sight));
    XMStoreFloat3(&u, viewUp);
    camera.SetPosition(p.x,p.y,p.z);
    camera.SetTarget(target.x,target.y,target.z);
    camera.SetUpDirection(u.x,u.y,u.z);
}

void ThirdPersonCameraController::ApplyPlayerFraming(Camera& camera, const AxisAlignedBoundingBox& bounds,
    const PhysicsWorld& world, ColliderId ignoredColliderId, float dt, float playerScale)
{
    using namespace DirectX;
    if (dt <= 0.f) return;
    if (m_hasCombatFocus) {
        m_playerFramingScale = 1.f;
        return;
    }

    // 急上昇では見上げが追いつく前に少し引いて、次の屋上を画面に残す。
    const float climb = ClimbFramingWeight();
    const float goal = std::lerp(playerScale, (std::min)(playerScale, 1.1f), climb * (2.f - climb));
    // 接続や解除のたびに距離が跳ねないよう、倍率の差だけをなじませる。
    const float blend = m_hasDisplayedEye ? 1.f - std::exp(-12.f * dt) : 1.f;
    // 柱を離した直後など、倍率差が大きい場合も一気に寄らない。
    const float step = (goal - m_playerFramingScale) * blend;
    const float maxStep = 4.f * dt;
    const float retreat = maxStep * (1.f + climb);
    m_playerFramingScale += m_hasDisplayedEye ? std::clamp(step, -retreat, maxStep) : step;
    // 手動視点はすでに寄せた位置から始まる。毎フレーム重ねて寄せない。
    if (m_playerFramingScale <= 1.001f || (m_manualCameraActive && m_hasManualOrbit)) return;

    const auto center = XMVectorScale(XMVectorAdd(XMLoadFloat3(&bounds.minimum),
        XMLoadFloat3(&bounds.maximum)), .5f);
    const auto eye = camera.GetPosition();
    const auto towardBody = XMVectorSubtract(center, XMLoadFloat3(&eye));
    const float distance = XMVectorGetX(XMVector3Length(towardBody));
    const float minimum = (std::max)(2.f, m_minimumDistance);
    if (distance <= minimum) return;
    float advance = distance - (std::max)(minimum, distance / m_playerFramingScale);
    XMFLOAT3 direction{};
    XMStoreFloat3(&direction, XMVectorScale(towardBody, 1.f / distance));
    FindSafeCameraDistance(eye, direction, advance, world, ignoredColliderId, advance, ActiveCollisionRadius());
    if (advance <= .001f) return;

    // 視線の向きは変えず、胴体中心の画面位置を保つ。画面端では全身が入る分だけ寄せる。
    const auto forward = camera.GetForwardDirection();
    const auto closerView = [&](float amount) {
        Camera view = camera;
        const XMFLOAT3 p{eye.x + direction.x * amount, eye.y + direction.y * amount,
            eye.z + direction.z * amount};
        view.SetPosition(p.x, p.y, p.z);
        view.SetTarget(p.x + forward.x * distance, p.y + forward.y * distance, p.z + forward.z * distance);
        return view;
    };
    const Camera desired = closerView(advance);
    if (BodyFitsInView(desired, bounds)) {
        camera = desired;
        return;
    }
    if (!BodyFitsInView(camera, bounds)) return;
    float low = 0.f;
    for (int i = 0; i < 7; ++i) {
        const float mid = (low + advance) * .5f;
        if (BodyFitsInView(closerView(mid), bounds)) low = mid;
        else advance = mid;
    }
    camera = closerView(low);
}

void ThirdPersonCameraController::CaptureManualOrbit(const Camera& camera, const DirectX::XMFLOAT3& pivot)
{
    using namespace DirectX;
    const auto eye = camera.GetPosition();
    m_manualOrbitOffset = {eye.x - pivot.x, eye.y - pivot.y, eye.z - pivot.z};
    m_manualCaptureDistance = XMVectorGetX(XMVector3Length(XMLoadFloat3(&m_manualOrbitOffset)));
    m_manualWallLookYaw = 0.f;
    const float orbitYaw = std::atan2(-m_manualOrbitOffset.x, -m_manualOrbitOffset.z);
    const float orbitPitch = std::atan2(-m_manualOrbitOffset.y, std::hypot(m_manualOrbitOffset.x, m_manualOrbitOffset.z));
    const auto look = camera.GetForwardDirection();
    m_orbitYawBias = orbitYaw - m_yaw;
    m_orbitPitchBias = orbitPitch - m_pitch;
    m_lookYawBias = std::atan2(look.x, look.z) - orbitYaw;
    m_lookPitchBias = std::atan2(look.y, std::hypot(look.x, look.z)) - orbitPitch;
    const auto up = camera.GetUpDirection();
    const float viewYaw = orbitYaw + m_lookYawBias;
    const auto right = XMVectorSet(std::cos(viewYaw), 0, -std::sin(viewYaw), 0);
    const auto levelUp = XMVector3Cross(XMLoadFloat3(&look), right);
    m_manualRoll = std::atan2(XMVectorGetX(XMVector3Dot(XMLoadFloat3(&up), right)),
        XMVectorGetX(XMVector3Dot(XMLoadFloat3(&up), levelUp)));
    m_hasManualOrbit = true;
}

bool ThirdPersonCameraController::TryManualOrbit(Camera& camera, const AxisAlignedBoundingBox& bounds,
    const DirectX::XMFLOAT3& previousCenter, const PhysicsWorld& world, ColliderId ignoredColliderId, float dt)
{
    using namespace DirectX;
    const auto low = XMLoadFloat3(&bounds.minimum);
    const auto high = XMLoadFloat3(&bounds.maximum);
    const auto center = XMVectorScale(XMVectorAdd(low, high), .5f);
    const float bodyRadius = .5f * XMVectorGetX(XMVector3Length(XMVectorSubtract(high, low)));
    const float minRadius = (std::max)(2.f, bodyRadius + ActiveCollisionRadius());
    const auto lastCenter = XMLoadFloat3(&previousCenter);
    const auto lastOffset = XMLoadFloat3(&m_manualOrbitOffset);
    auto eye = XMVectorAdd(center, lastOffset);
    // The player carries the pivot even before any look input is applied.
    // Sweep that motion as well, starting at the previous world-space eye.
    const auto carry = XMVectorSubtract(center, lastCenter);
    const float carryLength = XMVectorGetX(XMVector3Length(carry));
    if (carryLength > .00001f)
    {
        const auto previousEye = XMVectorAdd(lastCenter, lastOffset);
        const auto carryDirection = XMVectorScale(carry, 1.f / carryLength);
        XMFLOAT3 from{}, direction{};
        XMStoreFloat3(&from, previousEye);
        XMStoreFloat3(&direction, carryDirection);
        float safe = carryLength;
        if (FindSafeCameraDistance(from, direction, carryLength, world, ignoredColliderId, safe))
            eye = XMVectorAdd(previousEye, XMVectorScale(carryDirection, safe));
    }
    XMFLOAT3 offset{};
    XMStoreFloat3(&offset, XMVectorSubtract(eye, center));
    float radius = XMVectorGetX(XMVector3Length(XMLoadFloat3(&offset)));
    const auto clearsPlayer = [&](FXMVECTOR point)
    {
        return XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(point, XMVectorClamp(point, low, high)))) >= .35f * .35f;
    };
    if (radius < minRadius - .0001f || !clearsPlayer(eye)) return false;

    XMFLOAT3 eyePosition{};
    AxisAlignedBoundingBox eyeBox{};
    const auto extent = XMVectorReplicate(ActiveCollisionRadius());
    XMStoreFloat3(&eyeBox.minimum, XMVectorSubtract(eye, extent));
    XMStoreFloat3(&eyeBox.maximum, XMVectorAdd(eye, extent));
    std::vector<ColliderId> overlaps;
    world.OverlapAabb(eyeBox, overlaps, ignoredColliderId, ToCollisionMask(CollisionLayer::World));
    if (!overlaps.empty()) return false;

    float yaw = std::atan2(-offset.x, -offset.z);
    float pitch = std::atan2(-offset.y, std::hypot(offset.x, offset.z));
    const float desiredYaw = m_yaw + m_orbitYawBias;
    const float pendingYaw = XMScalarModAngle(desiredYaw - yaw);
    const float lastYaw = std::atan2(-m_manualOrbitOffset.x, -m_manualOrbitOffset.z);
    const float inputYaw = XMScalarModAngle(desiredYaw - lastYaw - m_manualWallLookYaw);
    // Reversing first unwinds the look offset. Once space opens, let the eye
    // catch up to that view without turning it a second time.
    float yawTravel = pendingYaw;
    if (m_manualWallLookYaw * inputYaw < 0 && pendingYaw * m_manualWallLookYaw > 0)
        yawTravel = 0.f;
    else if (std::abs(m_manualWallLookYaw) > .0001f)
    {
        constexpr float catchUpRate = XMConvertToRadians(75.f);
        const float maxTravel = std::abs(inputYaw) + catchUpRate * dt;
        yawTravel = std::clamp(pendingYaw, -maxTravel, maxTravel);
    }
    const float pitchLimit = XM_PIDIV2 - .001f;
    const float pitchTravel = std::clamp(m_pitch + m_orbitPitchBias, -pitchLimit, pitchLimit) - pitch;
    const int steps = (std::max)(1, static_cast<int>(std::ceil(
        (std::max)(std::abs(yawTravel), std::abs(pitchTravel)) / .02f)));

    bool sightChecked = false;
    const auto moveEye = [&](float nextYaw, float nextPitch, float nextRadius)
    {
        const auto next = XMVectorSubtract(center, XMVectorScale(OrbitForward(nextYaw, nextPitch), nextRadius));
        const auto travel = XMVectorSubtract(next, eye);
        const float length = XMVectorGetX(XMVector3Length(travel));
        if (!clearsPlayer(next)) return false;
        if (length > .00001f)
        {
            XMFLOAT3 from{}, direction{};
            XMStoreFloat3(&from, eye);
            XMStoreFloat3(&direction, XMVectorScale(travel, 1.f / length));
            float safe = length;
            if (FindSafeCameraDistance(from, direction, length, world, ignoredColliderId, safe)) return false;
            XMFLOAT3 nextPosition{};
            XMStoreFloat3(&nextPosition, next);
            if (!BodySightClear(nextPosition, bounds, world, ignoredColliderId)) return false;
            sightChecked = true;
        }
        eye = next;
        yaw = nextYaw;
        pitch = nextPitch;
        radius = nextRadius;
        return true;
    };

    bool yawBlocked = false, pitchBlocked = false, shortened = false;
    for (int i = 0; i < steps; ++i)
    {
        if (!yawBlocked && std::abs(yawTravel) > .00001f)
        {
            const float nextYaw = yaw + yawTravel / steps;
            if (!moveEye(nextYaw, pitch, radius))
            {
                // Only lateral obstruction retracts the boom. Looking down at the
                // floor keeps the current distance and the independent pitch limit.
                constexpr float retractSpeed = 10.f;
                const float shorter = (std::max)(minRadius + .001f, radius - retractSpeed * dt);
                yawBlocked = true;
                if (!shortened && inputYaw * yawTravel > .00000001f && shorter < radius &&
                    moveEye(yaw, pitch, shorter))
                {
                    shortened = true;
                    yawBlocked = !moveEye(nextYaw, pitch, radius);
                }
            }
        }
        if (!pitchBlocked && std::abs(pitchTravel) > .00001f)
            pitchBlocked = !moveEye(yaw, pitch + pitchTravel / steps, radius);
    }
    if (!shortened && !yawBlocked && std::abs(m_manualWallLookYaw) < .0001f && radius < m_manualCaptureDistance)
    {
        const float longer = (std::min)(m_manualCaptureDistance, radius + m_maximumReturnSpeed * dt);
        moveEye(yaw, pitch, longer);
    }
    XMStoreFloat3(&eyePosition, eye);
    if (!sightChecked && !BodySightClear(eyePosition, bounds, world, ignoredColliderId))
    {
        // Following a moving player can carry last frame's sight line just behind
        // a pillar, even when the eye itself is clear. Try the two nearby sides
        // of that edge before handing off to a different camera position.
        constexpr float slideSpeed = 12.f;
        const float horizontalRadius = (std::max)(.1f, radius * std::cos(pitch));
        const float arc = (std::min)(.2f, slideSpeed * dt / horizontalRadius);
        const float awayFromTurn = std::copysign(arc, -pendingYaw);
        constexpr int samplesPerSide = 3;
        for (int sample = 1; sample <= samplesPerSide; ++sample)
        {
            const float step = awayFromTurn * sample / samplesPerSide;
            if (moveEye(yaw + step, pitch, radius) || moveEye(yaw - step, pitch, radius)) break;
        }
        if (!sightChecked) return false;
        XMStoreFloat3(&eyePosition, eye);
    }

    // A wall can limit the position without consuming all of the requested look.
    // Cap the lead and check the actual projected body (including roll/aspect).
    constexpr float maxLookLead = XMConvertToRadians(22.f);
    float lookLead = std::clamp(XMScalarModAngle(desiredYaw - yaw), -maxLookLead, maxLookLead);
    const float viewPitch = std::clamp(pitch + m_lookPitchBias, -pitchLimit, pitchLimit);
    const auto aim = [&](float lead) { AimManualView(camera, eyePosition, yaw + m_lookYawBias + lead, viewPitch, m_manualRoll); };
    aim(lookLead);
    if (std::abs(lookLead) > .0001f && !BodyFitsInView(camera, bounds))
    {
        float lowFraction = 0.f, highFraction = 1.f;
        for (int i = 0; i < 6; ++i)
        {
            const float fraction = (lowFraction + highFraction) * .5f;
            aim(lookLead * fraction);
            if (BodyFitsInView(camera, bounds)) lowFraction = fraction;
            else highFraction = fraction;
        }
        lookLead *= lowFraction;
        aim(lookLead);
    }
    m_manualWallLookYaw = lookLead;
    m_yaw = yaw + lookLead - m_orbitYawBias;
    m_pitch = pitch - m_orbitPitchBias;
    XMStoreFloat3(&m_manualOrbitOffset, XMVectorSubtract(eye, center));
    m_characterFullyVisible = BodyFitsInView(camera, bounds);
    return true;
}

// Reduce the usual clearance only between opposing faces. A single wall or
// the two perpendicular faces of a corner still use the full camera volume.
bool ThirdPersonCameraController::FindNarrowPassage(const DirectX::XMFLOAT3& point, const PhysicsWorld& world,
    ColliderId ignored, NarrowPassage& passage) const
{
    using namespace DirectX;
    const auto origin = XMLoadFloat3(&point);
    const auto extent = XMVectorReplicate(m_collisionRadius);
    AxisAlignedBoundingBox box{};
    XMStoreFloat3(&box.minimum, XMVectorSubtract(origin, extent));
    XMStoreFloat3(&box.maximum, XMVectorAdd(origin, extent));
    std::vector<ColliderId> nearby;
    const auto mask = ToCollisionMask(CollisionLayer::World);
    world.OverlapAabb(box, nearby, ignored, mask);
    if (nearby.empty()) return false;

    const float reach = 4.f * m_collisionRadius + .02f;
    for (const XMFLOAT3 axis : {XMFLOAT3{1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}})
    {
        PhysicsRaycastHit side{}, opposite{};
        if (!world.Raycast({point, axis}, reach, side, ignored, mask)) continue;
        const auto& n = side.collision.normal;
        if (std::abs(n.y) > .15f || side.collision.distance <= .0001f) continue;
        const auto normal = XMVector3Normalize(XMVectorSet(n.x, 0, n.z, 0));
        XMFLOAT3 towardOpposite{};
        XMStoreFloat3(&towardOpposite, normal);
        if (!world.Raycast({point, towardOpposite}, reach, opposite, ignored, mask) ||
            opposite.colliderId == side.colliderId || opposite.collision.distance <= .0001f ||
            XMVectorGetX(XMVector3Dot(normal, XMLoadFloat3(&opposite.collision.normal))) > -.95f) continue;
        const float sideDistance = -side.collision.distance * XMVectorGetX(XMVector3Dot(XMLoadFloat3(&axis), normal));
        const float width = sideDistance + opposite.collision.distance;
        const float normalExtent = m_collisionRadius * (std::abs(towardOpposite.x) + std::abs(towardOpposite.z));
        if (width > 2.f * normalExtent + .01f) continue;
        passage.normal = towardOpposite;
        passage.midPlane = XMVectorGetX(XMVector3Dot(origin, normal)) + .5f * (opposite.collision.distance - sideDistance);
        return true;
    }
    return false;
}

void ThirdPersonCameraController::UpdatePassageClearance(const Camera& camera, const DirectX::XMFLOAT3& focus,
    const DirectX::XMFLOAT3& previousCenter, const PhysicsWorld& world, ColliderId ignored)
{
    using namespace DirectX;
    const bool wasInPassage = m_passageRadius > 0.f;
    bool found = FindNarrowPassage(focus, world, ignored, m_passage);
    const auto velocity = XMLoadFloat3(&m_framingVelocity);
    if (!found && XMVectorGetX(XMVector3LengthSq(velocity)) > .01f)
    {
        // A side-on eye has to travel several metres before the player crosses
        // the mouth. Start aligning while both the player and the path are visible.
        // Check the nearer point first so a second alley cannot take precedence.
        for (float seconds : {.25f, .75f, 1.5f})
        {
            XMFLOAT3 ahead{};
            const auto travel = XMVector3ClampLength(XMVectorScale(velocity, seconds), 0.f, 20.f);
            XMStoreFloat3(&ahead, XMVectorAdd(XMLoadFloat3(&focus), travel));
            NarrowPassage next{};
            if (!FindNarrowPassage(ahead, world, ignored, next)) continue;
            // A passage on the other side of a solid wall is not an entrance.
            XMFLOAT3 direction{};
            XMStoreFloat3(&direction, XMVector3Normalize(travel));
            PhysicsRaycastHit hit{};
            if (world.Raycast({focus, direction}, XMVectorGetX(XMVector3Length(travel)), hit,
                ignored, ToCollisionMask(CollisionLayer::World))) break;
            m_passage = next;
            found = true;
            break;
        }
    }
    const auto centerTravel = XMVectorSubtract(XMLoadFloat3(&focus), XMLoadFloat3(&previousCenter));
    const float followRange = (std::max)(2.1f, m_smoothedDesiredDistance) + m_collisionRadius;
    const bool canCarryEye = m_hasDisplayedEye && m_hasLastFramingCenter &&
        XMVectorGetX(XMVector3LengthSq(centerTravel)) <= followRange * followRange;
    if (!found && canCarryEye)
        found = FindNarrowPassage(m_lastDisplayedEye, world, ignored, m_passage);

    if (!found && wasInPassage && canCarryEye)
    {
        // The eye center can leave the portal while the trailing corners of the
        // normal camera cube still overlap its walls. Test both ends along the
        // alley axis so a floor continuing beyond the exit cannot hold this mode.
        const auto eye = XMLoadFloat3(&m_lastDisplayedEye);
        const auto axis = XMVectorSet(-m_passage.normal.z, 0.f, m_passage.normal.x, 0.f);
        const float halfLength = m_collisionRadius * (std::abs(m_passage.normal.x) + std::abs(m_passage.normal.z));
        const auto end = XMVectorScale(axis, halfLength);
        NarrowPassage nearby{};
        const auto straddlesExit = [&](FXMVECTOR point)
        {
            XMFLOAT3 sample{};
            XMStoreFloat3(&sample, XMVectorSubtract(point, end));
            if (FindNarrowPassage(sample, world, ignored, nearby)) return true;
            XMStoreFloat3(&sample, XMVectorAdd(point, end));
            return FindNarrowPassage(sample, world, ignored, nearby);
        };
        found = straddlesExit(eye) || straddlesExit(XMVectorAdd(eye, centerTravel));
    }

    if (found)
    {
        // Enclose the actual near clip rectangle (including its distance from
        // the eye). The same cube protects it through pitch, yaw and roll.
        XMFLOAT4X4 projection{};
        XMStoreFloat4x4(&projection, camera.GetProjectionMatrix());
        const float nearClip = -projection._43 / projection._33;
        const float halfWidth = nearClip / projection._11, halfHeight = nearClip / projection._22;
        m_passageRadius = (std::min)(m_collisionRadius,
            std::sqrt(nearClip * nearClip + halfWidth * halfWidth + halfHeight * halfHeight) + .015f);
    }
    else
    {
        m_passageRadius = 0.f;
        if (wasInPassage && canCarryEye && !m_manualCameraActive)
        {
            XMStoreFloat3(&m_framingOffset, XMVectorSubtract(XMLoadFloat3(&m_lastDisplayedEye),
                XMLoadFloat3(&previousCenter)));
            m_hasFramingOffset = true;
            m_recoveringWallFraming = true;
            m_framingCandidate = 0;
            m_framingHoldRemaining = 0.f;
            // If input was released at the portal, the passage can still be
            // easing a sideways look. Hand that orientation to the same
            // collision-checked blend used for ordinary manual release.
            const auto look = XMLoadFloat3(&m_lastDisplayedForward);
            const auto bodyDirection = XMVector3Normalize(XMVectorNegate(XMLoadFloat3(&m_framingOffset)));
            if (XMVectorGetX(XMVector3Dot(look, bodyDirection)) < std::cos(XMConvertToRadians(1.f)))
            {
                m_lastReturnEye = m_lastDisplayedEye;
                m_returnOffset = m_framingOffset;
                m_returnCenter = previousCenter;
                XMStoreFloat4(&m_returnRotation, XMQuaternionRotationMatrix(
                    XMMatrixTranspose(XMMatrixLookToLH(XMVectorZero(), look, XMVectorSet(0, 1, 0, 0)))));
                m_returnAge = 0.f;
                m_returnFromManual = true;
            }
        }
    }
}

bool ThirdPersonCameraController::TryPassageView(Camera& camera, const AxisAlignedBoundingBox& bounds,
    const DirectX::XMFLOAT3& focus, const DirectX::XMFLOAT3& previousCenter,
    const PhysicsWorld& world, ColliderId ignored, float dt)
{
    using namespace DirectX;
    const auto center = XMLoadFloat3(&focus);
    const auto normal = XMLoadFloat3(&m_passage.normal);
    const float lateral = std::clamp(m_passage.midPlane - XMVectorGetX(XMVector3Dot(center, normal)),
        -m_collisionRadius, m_collisionRadius);
    const auto middle = XMVectorAdd(center, XMVectorScale(normal, lateral));
    XMFLOAT3 anchor{};
    XMStoreFloat3(&anchor, middle);

    auto along = XMVectorSet(-m_passage.normal.z, 0, m_passage.normal.x, 0);
    auto forward = m_hasDisplayedEye ? XMVectorSubtract(center, XMLoadFloat3(&m_lastDisplayedEye)) : OrbitForward(m_yaw, 0);
    // Use the established side of the passage even when the player turns the
    // view across it. For a side-on entry the travel direction breaks the tie.
    if (std::abs(XMVectorGetX(XMVector3Dot(forward, along))) < 1.f &&
        std::abs(XMVectorGetX(XMVector3Dot(XMLoadFloat3(&m_framingVelocity), along))) > .5f)
        forward = XMLoadFloat3(&m_framingVelocity);
    if (XMVectorGetX(XMVector3Dot(forward, along)) > 0.f) along = XMVectorNegate(along);

    const auto clearEye = [&](FXMVECTOR point)
    {
        XMFLOAT3 eye{};
        XMStoreFloat3(&eye, point);
        const auto extent = XMVectorReplicate(ActiveCollisionRadius());
        AxisAlignedBoundingBox box{};
        XMStoreFloat3(&box.minimum, XMVectorSubtract(point, extent));
        XMStoreFloat3(&box.maximum, XMVectorAdd(point, extent));
        std::vector<ColliderId> overlaps;
        world.OverlapAabb(box, overlaps, ignored, ToCollisionMask(CollisionLayer::World));
        const auto nearest = XMVectorClamp(point, XMLoadFloat3(&bounds.minimum), XMLoadFloat3(&bounds.maximum));
        return overlaps.empty() && XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(point, nearest))) >= .35f * .35f &&
            BodySightClear(eye, bounds, world, ignored);
    };

    // Keep enough distance to frame the player along the alley. At a dead end,
    // the other direction can still have room to show the character.
    const float desired = (std::max)(2.1f, m_smoothedDesiredDistance);
    XMFLOAT3 direction{};
    XMStoreFloat3(&direction, along);
    float reach = desired;
    FindSafeCameraDistance(anchor, direction, desired, world, ignored, reach);
    if (reach < 2.05f)
    {
        const XMFLOAT3 otherDirection{-direction.x, 0, -direction.z};
        float otherReach = desired;
        FindSafeCameraDistance(anchor, otherDirection, desired, world, ignored, otherReach);
        if (otherReach > reach) { along = XMVectorNegate(along); reach = otherReach; }
    }
    auto goal = XMVectorAdd(middle, XMVectorScale(along, reach));
    const float rise = .3f - std::sin(m_pitch) * reach;
    XMFLOAT3 level{};
    XMStoreFloat3(&level, goal);
    float safeRise = std::abs(rise);
    const XMFLOAT3 vertical{0.f, std::copysign(1.f, rise), 0.f};
    FindSafeCameraDistance(level, vertical, safeRise, world, ignored, safeRise);
    // The player crosses a low entrance before the trailing eye does. Use
    // headroom at both ends so pitch cannot lift the eye over the approaching roof.
    FindSafeCameraDistance(anchor, vertical, safeRise, world, ignored, safeRise);
    const auto levelEye = goal;
    const auto raisedEye = [&](float height) { return XMVectorAdd(levelEye, XMVectorSet(0, vertical.y * height, 0, 0)); };
    goal = raisedEye(safeRise);
    if (!clearEye(goal))
    {
        // The eye can be outside the roof while its sight line cuts the lintel.
        // Lower the boom along the same passage before seeking another view.
        if (!clearEye(levelEye)) return false;
        float low = 0.f, high = safeRise;
        for (int i = 0; i < 7; ++i)
        {
            const float mid = (low + high) * .5f;
            if (clearEye(raisedEye(mid))) low = mid;
            else high = mid;
        }
        goal = raisedEye(low);
    }

    auto eye = goal;
    if (m_hasDisplayedEye)
    {
        const auto last = XMLoadFloat3(&m_lastDisplayedEye);
        XMFLOAT3 carriedTarget{};
        XMStoreFloat3(&carriedTarget, XMVectorAdd(last, XMVectorSubtract(center, XMLoadFloat3(&previousCenter))));
        const auto sweptCarry = SlideCamera(m_lastDisplayedEye, carriedTarget, world, ignored);
        const auto carried = XMLoadFloat3(&sweptCarry);
        const auto previous = clearEye(carried) ? carried : last;
        if (clearEye(previous))
        {
            const float sideOffset = std::abs(XMVectorGetX(XMVector3Dot(XMVectorSubtract(previous, middle), normal)));
            const float alignSpeed = (std::max)(m_maximumReturnSpeed, (std::min)(8.f, sideOffset * 3.f));
            const auto step = XMVector3ClampLength(XMVectorSubtract(goal, previous), 0, alignSpeed * dt);
            XMFLOAT3 from{}, to{};
            XMStoreFloat3(&from, previous);
            XMStoreFloat3(&to, XMVectorAdd(previous, step));
            const auto slid = SlideCamera(from, to, world, ignored);
            const auto candidate = XMLoadFloat3(&slid);
            eye = clearEye(candidate) ? candidate : previous;
        }
    }

    XMFLOAT3 position{};
    XMStoreFloat3(&position, eye);
    const float baseYaw = std::atan2(focus.x - position.x, focus.z - position.z);
    const float basePitch = std::atan2(focus.y - position.y, std::hypot(focus.x - position.x, focus.z - position.z));
    float lookYaw = 0.f, lookPitch = 0.f;
    if (m_hasDisplayedEye)
    {
        const auto& f = m_lastDisplayedForward;
        const auto& p = m_lastDisplayedEye;
        const float oldYaw = std::atan2(previousCenter.x - p.x, previousCenter.z - p.z);
        const float oldPitch = std::atan2(previousCenter.y - p.y, std::hypot(previousCenter.x - p.x, previousCenter.z - p.z));
        const float keep = m_manualCameraActive ? 1.f : std::exp(-8.f * dt);
        lookYaw = std::clamp(keep * XMScalarModAngle(std::atan2(f.x, f.z) - oldYaw) + m_manualLookDelta.x,
            -XMConvertToRadians(25.f), XMConvertToRadians(25.f));
        lookPitch = std::clamp(keep * (std::asin(std::clamp(f.y, -1.f, 1.f)) - oldPitch) + m_manualLookDelta.y,
            -XMConvertToRadians(15.f), XMConvertToRadians(15.f));
    }
    const auto aim = [&](float fraction) { AimManualView(camera, position, baseYaw + lookYaw * fraction, basePitch + lookPitch * fraction, 0.f); };
    aim(1.f);
    if (!BodyFitsInView(camera, bounds))
    {
        float low = 0.f, high = 1.f;
        for (int i = 0; i < 6; ++i)
        {
            const float mid = (low + high) * .5f;
            aim(mid);
            if (BodyFitsInView(camera, bounds)) low = mid;
            else high = mid;
        }
        aim(low);
    }
    m_characterFullyVisible = BodyFitsInView(camera, bounds);
    m_framingCandidate = 0;
    m_framingHoldRemaining = 0.f;
    m_hasFramingOffset = false;
    m_returnFromManual = false; // This view already blends from the displayed manual pose.
    if (m_manualCameraActive)
    {
        CaptureManualOrbit(camera, focus);
        // The physical eye can catch up with this look as the corridor opens.
        // Keeping it as an orbit bias would permanently aim past the player,
        // then swing back through that entire angle on button release.
        m_manualWallLookYaw = m_lookYawBias;
        m_orbitYawBias += m_manualWallLookYaw;
        m_lookYawBias = 0.f;
        m_manualOrbitUsedPassage = true;
    }
    return true;
}

bool ThirdPersonCameraController::TryCornerView(Camera& camera, const AxisAlignedBoundingBox& bounds,
    const DirectX::XMFLOAT3& focus, const DirectX::XMFLOAT3& previousCenter,
    const PhysicsWorld& world, ColliderId ignored, float predictionDistance, float dt)
{
    using namespace DirectX;
    if ((!m_skimmingCorner && predictionDistance <= .01f) ||
        !m_hasDisplayedEye || m_hasCombatFocus || PreferRearSwingView() || m_returnFromManual ||
        m_manualCameraActive || m_passageRadius > 0.f || !m_enableWallSlide)
        return false;

    const auto baseEye = camera.GetPosition();
    const auto forward = camera.GetForwardDirection();
    const auto direction = XMLoadFloat3(&forward);
    // Inspect the rear view at its requested distance, even if the boom has
    // already shortened. The shortened eye can falsely report a clear path.
    const auto nominalEye = XMVectorSubtract(XMLoadFloat3(&baseEye), XMVectorScale(direction,
        (std::max)(0.f, m_smoothedDesiredDistance - m_currentDistance)));
    const auto lastEye = XMLoadFloat3(&m_lastDisplayedEye);
    const auto carried = XMVectorAdd(lastEye, XMVectorSubtract(XMLoadFloat3(&focus), XMLoadFloat3(&previousCenter)));
    auto goal = nominalEye;
    bool skimming = false;
    bool approachingWall = false;
    const float horizontalSpeed = std::hypot(m_framingVelocity.x, m_framingVelocity.z);
    if (predictionDistance > .01f && horizontalSpeed >= (std::max)(.01f, m_wallPredictionMinimumSpeed))
    {
        XMFLOAT3 travel{};
        XMStoreFloat3(&travel, XMVector3Normalize(XMLoadFloat3(&m_framingVelocity)));
        const auto blocked = [&](XMVECTOR eye)
        {
            XMFLOAT3 origin{};
            XMStoreFloat3(&origin, eye);
            float safeDistance;
            if (FindSafeCameraDistance(origin, travel, predictionDistance, world, ignored, safeDistance))
                return true;
            // The boom can cut across the corner before the eye itself arrives.
            // Check its rear half at the predicted position; the player can
            // already be touching the wall at the other end.
            const auto boom = XMVectorSubtract(XMLoadFloat3(&focus), eye);
            const float length = XMVectorGetX(XMVector3Length(boom));
            if (length < .01f) return false;
            XMFLOAT3 future{}, inward{};
            XMStoreFloat3(&future, XMVectorAdd(eye, XMVectorScale(XMLoadFloat3(&travel), predictionDistance)));
            XMStoreFloat3(&inward, XMVectorScale(boom, 1.f / length));
            return FindSafeCameraDistance(future, inward, length * .55f, world, ignored, safeDistance);
        };
        if (blocked(nominalEye))
        {
            approachingWall = true;
            // If no new path clears the whole horizon, keep the previously
            // reached side while the obstacle passes the camera.
            if (m_skimmingCorner)
                goal = carried;
            // Try either side of the flight path. A broad wall in front of both
            // paths stays with the ordinary collision solver.
            const auto lateral = XMVector3Normalize(XMVectorSet(-travel.z, 0, travel.x, 0));
            const float firstSide = XMVectorGetX(XMVector3Dot(XMVectorSubtract(carried, nominalEye), lateral)) < 0.f ? -1.f : 1.f;
            const float limit = .65f * m_smoothedDesiredDistance;
            const float stride = (std::max)({.3f, m_collisionRadius, limit / 10.f});
            for (float offset = stride; !skimming && offset <= limit; offset += stride)
                for (float side : {firstSide, -firstSide})
                {
                    const auto alternate = XMVectorAdd(nominalEye, XMVectorScale(lateral, offset * side));
                    XMFLOAT3 eye{};
                    XMStoreFloat3(&eye, alternate);
                    if (blocked(alternate) || !BodySightClear(eye, bounds, world, ignored)) continue;
                    goal = alternate;
                    skimming = true;
                    break;
                }
        }
    }
    if (!skimming && !m_skimmingCorner) return false;

    // Only the correction relative to the moving player is rate limited. Sweep
    // the full world-space displacement from the eye that was actually drawn.
    const auto delta = XMVectorSubtract(goal, carried);
    const float error = XMVectorGetX(XMVector3Length(delta));
    const float rate = skimming ? 18.f : m_maximumReturnSpeed;
    const float step = (std::min)(error, rate * dt);
    XMFLOAT3 destination{};
    XMStoreFloat3(&destination, XMVectorAdd(carried, XMVectorScale(delta, error > .0001f ? step / error : 0.f)));
    const auto eye = SlideCamera(m_lastDisplayedEye, destination, world, ignored);
    const auto position = XMLoadFloat3(&eye);
    const auto nearest = XMVectorClamp(position, XMLoadFloat3(&bounds.minimum), XMLoadFloat3(&bounds.maximum));
    if (XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(position, nearest))) < .35f * .35f ||
        !BodySightClear(eye, bounds, world, ignored)) return false;
    const auto radius = XMVectorReplicate(ActiveCollisionRadius());
    AxisAlignedBoundingBox box{};
    XMStoreFloat3(&box.minimum, XMVectorSubtract(position, radius));
    XMStoreFloat3(&box.maximum, XMVectorAdd(position, radius));
    std::vector<ColliderId> overlaps;
    world.OverlapAabb(box, overlaps, ignored, ToCollisionMask(CollisionLayer::World));
    if (!overlaps.empty()) return false;

    // Keep looking down the route as the camera shifts sideways.
    const float lookDistance = (std::max)(2.f, 2.f * m_smoothedDesiredDistance);
    const auto routeTarget = XMVectorAdd(nominalEye, XMVectorScale(direction, lookDistance));
    const auto routeForward = XMVector3Normalize(XMVectorSubtract(routeTarget, position));
    const auto previousLook = XMLoadFloat3(&m_lastFramingForward);
    const float angle = XMVectorGetX(XMVector3AngleBetweenNormals(previousLook, routeForward));
    const float maxTurn = XMConvertToRadians(100.f) * dt;
    auto look = routeForward;
    if (angle > maxTurn)
    {
        auto axis = XMVector3Cross(previousLook, routeForward);
        if (XMVectorGetX(XMVector3LengthSq(axis)) < 1.e-8f)
            axis = XMVector3Orthogonal(previousLook);
        look = XMVector3Rotate(previousLook, XMQuaternionRotationAxis(axis, maxTurn));
    }
    const auto lookTarget = XMVectorAdd(position, XMVectorScale(look, lookDistance));
    XMFLOAT3 target{};
    XMStoreFloat3(&target, lookTarget);
    Camera framed = camera;
    framed.SetPosition(eye.x, eye.y, eye.z);
    framed.SetTarget(target.x, target.y, target.z);
    if (!BodyFitsInView(framed, bounds))
    {
        // The original look-ahead can put the feet just outside the framing
        // margin once the eye has shifted. Re-aim only as far as necessary.
        framed.SetTarget(focus.x, focus.y, focus.z);
        if (!BodyFitsInView(framed, bounds)) return false;
        float low = 0.f, high = 1.f;
        for (int i = 0; i < 8; ++i)
        {
            const float weight = (low + high) * .5f;
            XMFLOAT3 point{};
            XMStoreFloat3(&point, XMVectorLerp(lookTarget, XMLoadFloat3(&focus), weight));
            framed.SetTarget(point.x, point.y, point.z);
            if (BodyFitsInView(framed, bounds)) high = weight;
            else low = weight;
        }
        XMStoreFloat3(&target, XMVectorLerp(lookTarget, XMLoadFloat3(&focus), high));
        framed.SetTarget(target.x, target.y, target.z);
    }
    camera = framed;
    const auto cornerForward = framed.GetForwardDirection();
    m_wallSlideApplied = skimming;
    m_skimmingCorner = approachingWall ||
        XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(position, XMLoadFloat3(&baseEye)))) > .0001f ||
        XMVectorGetX(XMVector3Dot(direction, XMLoadFloat3(&cornerForward))) < .99999f;
    m_hasFramingOffset = false;
    m_framingHoldRemaining = 0.f;
    m_framingCandidate = 0;
    m_recoveringWallFraming = false;
    m_characterFullyVisible = true;
    return true;
}

void ThirdPersonCameraController::ResolveCharacterFraming(Camera& camera,
    const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world,
    ColliderId ignoredColliderId, float dt)
{
    using namespace DirectX;
    m_wallSlideApplied = false;
    if (dt <= 0.0f) return;
    if (!m_enableCharacterFraming)
    {
        m_skimmingCorner = false;
        m_passageRadius = 0.f;
        m_hasFramingOffset = false;
        m_characterFullyVisible = false;
        return;
    }
    const XMVECTOR center = XMVectorScale(XMVectorAdd(
        XMLoadFloat3(&bounds.minimum), XMLoadFloat3(&bounds.maximum)), 0.5f);
    XMFLOAT3 focus{};
    XMStoreFloat3(&focus, center);
    const XMFLOAT3 previousCenter = m_hasLastFramingCenter ? m_lastFramingCenter : focus;
    UpdatePassageClearance(camera, focus, previousCenter, world, ignoredColliderId);
    m_lastFramingCenter = focus;
    m_hasLastFramingCenter = true;
    const XMVECTOR extent = XMVectorScale(XMVectorSubtract(
        XMLoadFloat3(&bounds.maximum), XMLoadFloat3(&bounds.minimum)), 0.5f);
    const float radius = XMVectorGetX(XMVector3Length(extent));
    const auto projection = camera.GetProjectionMatrix();
    XMFLOAT4X4 projectionValues{};
    XMStoreFloat4x4(&projectionValues, projection);
    const float halfAngle = std::atan(0.85f /
        (std::max)(projectionValues._11, projectionValues._22));
    const float preferredDistance = (std::max)(
        m_smoothedDesiredDistance, radius / std::sin(halfAngle) + m_collisionPadding);

    const auto safePosition = [&](XMVECTOR desired)
    {
        const XMVECTOR offset = XMVectorSubtract(desired, center);
        const float length = XMVectorGetX(XMVector3Length(offset));
        if (length < 0.0001f) return center;
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, XMVectorScale(offset, 1.0f / length));
        // The character may fit closer to a wall than the camera's clearance box.
        // Escape that initial overlap only along an unobstructed center ray.
        PhysicsRaycastHit rayHit{};
        float limit = length;
        if (world.Raycast(Ray{focus, direction}, length, rayHit, ignoredColliderId,
            ToCollisionMask(CollisionLayer::World)))
            limit = (std::max)(0.0f, rayHit.collision.distance - ActiveCollisionRadius() - m_collisionPadding);
        std::vector<ColliderId> initialOverlaps;
        const auto cameraExtent = XMVectorReplicate(ActiveCollisionRadius());
        float start = 0.0f;
        XMFLOAT3 sweepOrigin{};
        for (;;)
        {
            const auto point = XMVectorAdd(center, XMVectorScale(XMLoadFloat3(&direction), start));
            AxisAlignedBoundingBox box{};
            XMStoreFloat3(&box.minimum, XMVectorSubtract(point, cameraExtent));
            XMStoreFloat3(&box.maximum, XMVectorAdd(point, cameraExtent));
            world.OverlapAabb(box, initialOverlaps, ignoredColliderId, ToCollisionMask(CollisionLayer::World));
            if (initialOverlaps.empty()) { XMStoreFloat3(&sweepOrigin, point); break; }
            start += 0.05f;
            if (start > (std::min)(limit, 2.0f * ActiveCollisionRadius())) return center;
        }
        float distance = limit - start;
        FindSafeCameraDistance(sweepOrigin, direction, distance, world, ignoredColliderId, distance);
        return XMVectorAdd(center, XMVectorScale(XMLoadFloat3(&direction), start + distance));
    };
    const auto outsideCharacter = [&](XMVECTOR position)
    {
        const auto nearest = XMVectorClamp(position,
            XMLoadFloat3(&bounds.minimum), XMLoadFloat3(&bounds.maximum));
        const bool clear = XMVectorGetX(XMVector3Length(XMVectorSubtract(position, nearest))) >= 0.35f;
        // Manual orbit must recover before the camera reaches the character,
        // not only after its center has entered the mesh.
        return clear && (!m_manualCameraActive ||
            XMVectorGetX(XMVector3Length(XMVectorSubtract(position, center))) >= (std::max)(2.0f, radius + ActiveCollisionRadius()));
    };
    const auto clearOfWorld = [&](XMVECTOR position)
    {
        const auto cameraExtent = XMVectorReplicate(ActiveCollisionRadius());
        AxisAlignedBoundingBox box{};
        XMStoreFloat3(&box.minimum, XMVectorSubtract(position, cameraExtent));
        XMStoreFloat3(&box.maximum, XMVectorAdd(position, cameraExtent));
        std::vector<ColliderId> overlaps;
        world.OverlapAabb(box, overlaps, ignoredColliderId, ToCollisionMask(CollisionLayer::World));
        return overlaps.empty();
    };
    const auto aim = [](Camera& view, XMVECTOR position, XMVECTOR direction)
    {
        XMFLOAT3 p{}, d{};
        XMStoreFloat3(&p, position);
        XMStoreFloat3(&d, direction);
        view.SetPosition(p.x, p.y, p.z);
        view.SetTarget(p.x + d.x, p.y + d.y, p.z + d.z);
        view.SetUpDirection(0, 1, 0);
    };
    const auto bodySightClear = [&](const Camera& view)
    {
        return BodySightClear(view.GetPosition(), bounds, world, ignoredColliderId);
    };
    const auto fullBodyVisible = [&](const Camera& view)
    {
        return BodyFitsInView(view, bounds) && bodySightClear(view);
    };

    const auto originalPosition = camera.GetPosition();
    const auto originalForward = camera.GetForwardDirection();
    const auto returnLook = [&](XMVECTOR position, XMVECTOR bodyDirection)
    {
        const float remaining = XMVectorGetX(XMVector3Length(
            XMVectorSubtract(position, XMLoadFloat3(&originalPosition))));
        float weight = std::clamp(1.f - remaining / 2.f, 0.f, 1.f);
        weight = weight * weight * (3.f - 2.f * weight);
        const auto blended = XMVectorLerp(bodyDirection, XMLoadFloat3(&originalForward), weight);
        return XMVectorGetX(XMVector3LengthSq(blended)) > .0001f ?
            XMVector3Normalize(blended) : bodyDirection;
    };

    if (m_passageRadius > 0.f || m_manualCameraActive) m_skimmingCorner = false;
    if (m_passageRadius > 0.f && TryPassageView(camera, bounds, focus, previousCenter, world, ignoredColliderId, dt))
        return;

    if (m_manualCameraActive && m_hasManualOrbit &&
        TryManualOrbit(camera, bounds, previousCenter, world, ignoredColliderId, dt))
    {
        m_hasFramingOffset = false;
        m_framingCandidate = 0;
        m_framingHoldRemaining = 0.f;
        return;
    }

    // While the mouse button is held, Update() already owns the requested orbit
    // and its collision-shortened distance.  A second composition solver here
    // used to steer the view back toward the body and interpolate from an old
    // side candidate, which fought the mouse and could pull the camera into the
    // character.  Keep manual input authoritative unless an emergency escape is
    // required because the base collision result is actually inside the body.
    if (m_manualCameraActive && outsideCharacter(XMLoadFloat3(&originalPosition)) &&
        clearOfWorld(XMLoadFloat3(&originalPosition)) && fullBodyVisible(camera))
    {
        m_framingCandidate = 0;
        m_framingHoldRemaining = 0.0f;
        m_hasFramingOffset = false;
        m_characterFullyVisible = true;
        CaptureManualOrbit(camera, focus);
        return;
    }

    const float predictionSpeed = XMVectorGetX(XMVector3Length(XMLoadFloat3(&m_framingVelocity)));
    const bool allowPrediction = !m_manualCameraActive &&
        (m_mode == CameraMode::Wire || m_traversalSteeringActive) &&
        predictionSpeed >= m_wallPredictionMinimumSpeed;
    const float predictionDistance = (std::min)(m_wallPredictionMaxDistance,
        allowPrediction ? predictionSpeed * m_wallPredictionSeconds : 0.0f);
    if (TryCornerView(camera, bounds, focus, previousCenter, world, ignoredColliderId, predictionDistance, dt))
        return;
    m_skimmingCorner = false;
    const auto approachRisk = [&](const Camera& view)
    {
        if (predictionDistance < 0.01f || predictionSpeed < 0.01f) return 0.0f;
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, XMVectorScale(XMLoadFloat3(&m_framingVelocity), 1.0f / predictionSpeed));
        float safeTravel = predictionDistance;
        if (!FindSafeCameraDistance(view.GetPosition(), direction, predictionDistance,
            world, ignoredColliderId, safeTravel)) return 0.0f;
        return std::clamp(1.0f - safeTravel / predictionDistance, 0.0f, 1.0f);
    };
    constexpr std::array elevations{0.f, 20.f, 80.f};
    constexpr std::array angles{0.f, -25.f, 25.f, -50.f, 50.f, -70.f, 70.f, -100.f, 100.f, -135.f, 135.f, 180.f};
    struct Candidate { XMFLOAT3 position; float score; bool full; bool outside; float risk; int rearPriority; };
    std::array<Candidate, 1 + elevations.size() * angles.size()> candidates;
    size_t nextCandidate = 0;
    const bool manualFraming = m_manualCameraActive || m_manualRotationSuppressionTimer > 0.0f;
    const bool originalFull = fullBodyVisible(camera);
    const bool originalSightClear = bodySightClear(camera);
    const bool originalOutside = outsideCharacter(XMLoadFloat3(&originalPosition)) &&
        clearOfWorld(XMLoadFloat3(&originalPosition));
    const float originalRisk = manualFraming ? 0.0f : approachRisk(camera);
    if (m_recoveringWallFraming && m_hasFramingOffset && !m_hasCombatFocus &&
        m_recoveringCameraDistance && !originalFull)
    {
        // While the base view is still shortened, keep the last usable side.
        // Picking a wider view across the street here would make two turns:
        // away from the requested view, then back again when its boom clears.
        const auto heldEye = XMVectorAdd(center, XMLoadFloat3(&m_framingOffset));
        if (outsideCharacter(heldEye) && clearOfWorld(heldEye))
        {
            Camera held = camera;
            aim(held, heldEye, returnLook(heldEye, XMVector3Normalize(XMVectorSubtract(center, heldEye))));
            if (fullBodyVisible(held) && approachRisk(held) == 0.f)
            {
                m_framingCandidate = 0;
                m_framingHoldRemaining = 0.f;
                m_characterFullyVisible = true;
                camera = held;
                return;
            }
        }
    }
    // Prefer the camera already produced by Update while it is safe.  It carries
    // the intended look-ahead, pitch, roll and collision response; replacing it
    // every frame was the source of small angle changes during ordinary travel.
    const float partialVisibilityScore = !m_hasCombatFocus && predictionSpeed >= 4.0f ?
        93.0f : 85.0f;
    const float originalScore = (originalFull ? 100.0f :
        (originalSightClear && !manualFraming ? partialVisibilityScore : 0.0f)) +
        (originalOutside ? 0.0f : -1000.0f) + 14.0f - originalRisk * 140.0f;
    const bool preferRear = PreferRearSwingView() && !manualFraming;
    const auto rearPriority = [&](float angle, float elevation, bool usable, float risk, float distance) {
        if (!preferRear || !usable || distance < (std::max)(2.f,radius+ActiveCollisionRadius())) return 0;
        if (angle == 0.f && elevation == 0.f && risk < .12f) return 2;
        if (std::abs(angle) <= 25.f && elevation <= 20.f && risk < .65f) return 1;
        return 0;
    };
    const auto originalDistance = XMVectorGetX(XMVector3Length(XMVectorSubtract(center,XMLoadFloat3(&originalPosition))));
    m_framingHoldRemaining = (std::max)(0.0f, m_framingHoldRemaining - dt);
    const int originalPriority = rearPriority(0,0,originalFull && originalOutside,originalRisk,originalDistance);
    // A clear original view scores 114. Alternative views are limited to 110
    // by their collision-clamped distance. Check rear priority before skipping them.
    if (m_framingCandidate == 0 && !m_hasFramingOffset && originalFull && originalOutside &&
        originalRisk == 0.f && (!preferRear || originalPriority == 2))
    {
        m_characterFullyVisible = true;
        return;
    }
    candidates[nextCandidate++] = {originalPosition, originalScore, originalFull, originalOutside, originalRisk,
        originalPriority};
    for (float elevation : elevations)
    {
        for (float angle : angles)
        {
            const float yaw = DisplayYaw() + XMConvertToRadians(angle);
            const float pitch = std::clamp(-m_pitch + XMConvertToRadians(elevation),
                XMConvertToRadians(manualFraming ? -65.0f : 5.0f), XMConvertToRadians(65.0f));
            const auto direction = XMVectorSet(-std::sin(yaw) * std::cos(pitch),
                std::sin(pitch), -std::cos(yaw) * std::cos(pitch), 0);
            const auto position = safePosition(XMVectorAdd(center,
                XMVectorScale(direction, preferredDistance)));
            const float distance = XMVectorGetX(XMVector3Length(XMVectorSubtract(position, center)));
            Camera view = camera;
            aim(view, position, distance > 0.001f ?
                XMVector3Normalize(XMVectorSubtract(center, position)) : XMLoadFloat3(&originalForward));
            const bool full = fullBodyVisible(view);
            const bool outside = outsideCharacter(position);
            const float risk = manualFraming ? 0.0f : approachRisk(view);
            const float score = (full ? 100.0f : 0.0f) + (outside ? 0.0f : -1000.0f) +
                10.0f * distance / preferredDistance - std::abs(angle) * 0.08f - elevation * 0.04f - risk * 140.0f;
            candidates[nextCandidate++] = {view.GetPosition(), score, full, outside, risk,
                rearPriority(angle,elevation,full && outside && (!preferRear || clearOfWorld(position)),risk,distance)};
        }
    }

    int best = 0;
    for (int i = 1; i < static_cast<int>(candidates.size()); ++i)
        if (candidates[i].rearPriority > candidates[best].rearPriority ||
            (candidates[i].rearPriority == candidates[best].rearPriority && candidates[i].score > candidates[best].score)) best = i;
    const int previousCandidate = m_framingCandidate;
    const auto& previous = candidates[previousCandidate];
    // While dragging, rotate the existing composition with the mouse instead of
    // selecting a new side each time a corner crosses the screen's framing margin.
    // Safety still allows switching when this side would enter the character.
    if (manualFraming && m_framingCandidate != 0 && previous.outside)
        best = m_framingCandidate;
    // Preserve the chosen side while it remains usable, unless a full-body view is recovered.
    if (best != m_framingCandidate && !(manualFraming && m_framingCandidate == 0) &&
        !(previous.risk > candidates[best].risk + 0.2f) &&
        !(candidates[best].outside && !previous.outside) &&
        (m_framingHoldRemaining > 0 || (previous.rearPriority == candidates[best].rearPriority &&
            candidates[best].score < previous.score + 4.0f)))
        best = m_framingCandidate;
    if (best != m_framingCandidate)
    {
        if (!m_manualCameraActive && best == 0 && m_hasFramingOffset)
            m_recoveringWallFraming = true;
        m_framingCandidate = best;
        m_framingHoldRemaining = 0.5f;
    }
    const auto selectedPosition = candidates[best].position;

    // With no active wall correction, preserve Update's camera exactly instead
    // of applying a second position and look-direction smoothing pass.
    // Selecting the normal view does not mean the physical return has completed.
    // Keep the collision-checked transition alive until its offset converges.
    const float returnError = m_hasFramingOffset ? XMVectorGetX(XMVector3Length(
        XMVectorSubtract(XMVectorAdd(center, XMLoadFloat3(&m_framingOffset)),
            XMLoadFloat3(&originalPosition)))) : 0.f;
    if (best == 0 && originalOutside && (!m_hasFramingOffset || returnError < .01f))
    {
        m_hasFramingOffset = false;
        m_recoveringWallFraming = false;
        m_characterFullyVisible = originalFull;
        return;
    }
    if (!m_hasFramingOffset)
    {
        XMStoreFloat3(&m_framingOffset, XMVectorSubtract(XMLoadFloat3(&originalPosition), center));
        m_hasFramingOffset = true;
    }
    const float blend = 1.0f - std::exp(-m_framingBlendSpeed * dt);
    const auto oldPosition = XMVectorAdd(center, XMLoadFloat3(&m_framingOffset));
    const auto selectedOffset = XMVectorSubtract(XMLoadFloat3(&selectedPosition), center);
    const float oldDistance = XMVectorGetX(XMVector3Length(XMLoadFloat3(&m_framingOffset)));
    const float selectedDistance = XMVectorGetX(XMVector3Length(selectedOffset));
    auto proposed = XMVectorLerp(oldPosition, XMLoadFloat3(&selectedPosition), blend);
    if (oldDistance > 0.001f && selectedDistance > 0.001f)
    {
        // Orbit at the available radius before extending; a straight chord can stick on corners.
        auto direction = XMVectorLerp(XMVectorScale(XMLoadFloat3(&m_framingOffset), 1.0f / oldDistance),
            XMVectorScale(selectedOffset, 1.0f / selectedDistance), blend);
        if (XMVectorGetX(XMVector3LengthSq(direction)) > 0.0001f)
        {
            // Candidate changes must not request a sudden inward zoom either.
            // Actual collision correction below remains immediate when necessary.
            const float distance = oldDistance + std::clamp(
                (selectedDistance - oldDistance) * blend,
                -m_maximumReturnSpeed * dt, m_maximumReturnSpeed * dt);
            proposed = XMVectorAdd(center, XMVectorScale(XMVector3Normalize(direction), distance));
        }
    }
    if (m_recoveringWallFraming)
    {
        // At an alley exit the preferred side and elevation can both change as
        // clearance opens. Limit the whole move relative to the moving player,
        // including travel around the character, before checking its swept path.
        const auto adjustment = XMVectorSubtract(proposed, oldPosition);
        const float length = XMVectorGetX(XMVector3Length(adjustment));
        const float maxStep = m_maximumReturnSpeed * dt;
        if (length > maxStep && length > .00001f)
            proposed = XMVectorAdd(oldPosition, XMVectorScale(adjustment, maxStep / length));
    }
    auto position = safePosition(proposed);
    // Sweep the transition too, so a side change cannot pass through a corner.
    XMFLOAT3 oldPoint{};
    XMStoreFloat3(&oldPoint, oldPosition);
    std::vector<ColliderId> overlaps;
    const auto padding = XMVectorReplicate(ActiveCollisionRadius());
    AxisAlignedBoundingBox oldBox{};
    XMStoreFloat3(&oldBox.minimum, XMVectorSubtract(oldPosition, padding));
    XMStoreFloat3(&oldBox.maximum, XMVectorAdd(oldPosition, padding));
    world.OverlapAabb(oldBox, overlaps, ignoredColliderId, ToCollisionMask(CollisionLayer::World));
    const auto travel = XMVectorSubtract(position, oldPosition);
    const float travelLength = XMVectorGetX(XMVector3Length(travel));
    if (overlaps.empty() && travelLength > 0.001f)
    {
        // First compute the safe non-sliding fallback. This is also the result
        // when a tangent route would lose body clearance or line of sight.
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, XMVectorScale(travel, 1.0f / travelLength));
        float safeTravel = travelLength;
        FindSafeCameraDistance(oldPoint, direction, travelLength, world, ignoredColliderId, safeTravel);
        position = XMVectorAdd(oldPosition, XMVectorScale(XMLoadFloat3(&direction), safeTravel));

        if (m_enableWallSlide)
        {
            XMFLOAT3 destination{};
            XMStoreFloat3(&destination, proposed);
            const auto slidPoint = SlideCamera(oldPoint, destination, world, ignoredColliderId);
            const auto slid = XMLoadFloat3(&slidPoint);
            // Validate only: never replace the slide with a radial projection.
            // The slide solver owns its path; the final view uses its endpoint.
            AxisAlignedBoundingBox slideBox{};
            XMStoreFloat3(&slideBox.minimum, XMVectorSubtract(slid, padding));
            XMStoreFloat3(&slideBox.maximum, XMVectorAdd(slid, padding));
            world.OverlapAabb(slideBox, overlaps, ignoredColliderId, ToCollisionMask(CollisionLayer::World));
            bool visible = overlaps.empty() && outsideCharacter(slid);
            for (float fraction : {0.1f, 0.5f, 0.9f})
            {
                if (!visible) break;
                const auto bodyPoint = XMVectorSet(focus.x,
                    bounds.minimum.y + (bounds.maximum.y - bounds.minimum.y) * fraction, focus.z, 0);
                const auto sight = XMVectorSubtract(bodyPoint, slid);
                const float sightLength = XMVectorGetX(XMVector3Length(sight));
                if (sightLength < 0.001f) { visible = false; break; }
                Ray ray{};
                ray.origin = slidPoint;
                XMStoreFloat3(&ray.direction, XMVectorScale(sight, 1.0f / sightLength));
                PhysicsRaycastHit hit{};
                visible = !world.Raycast(ray, sightLength, hit, ignoredColliderId,
                    ToCollisionMask(CollisionLayer::World));
            }
            if (visible)
            {
                m_wallSlideApplied = XMVectorGetX(XMVector3LengthSq(
                    XMVectorSubtract(slid, position))) > 0.000001f;
                position = slid;
            }
        }
    }
    // A smooth transition must not spend several frames inside the character.
    // If the previous orbit has collapsed, recover to the already checked escape view.
    const bool emergencyEscape = !outsideCharacter(position) && candidates[best].outside;
    if (emergencyEscape)
    {
        position = XMLoadFloat3(&selectedPosition);
        m_wallSlideApplied = false;
    }
    XMStoreFloat3(&m_framingOffset, XMVectorSubtract(position, center));
    // Position is already smoothed. Derive the view from that final position
    // rather than independently interpolating toward a candidate's direction.
    auto look = XMVectorSubtract(center, position);
    if (XMVectorGetX(XMVector3LengthSq(look)) < 0.0001f) look = XMLoadFloat3(&originalForward);
    look = XMVector3Normalize(look);
    if (best == 0)
    {
        look = returnLook(position, look);
    }
    aim(camera, position, look);
    if (!manualFraming && m_combatLookBlend > .001f)
    {
        const auto enemyLook = XMVectorSubtract(XMLoadFloat3(&m_combatFocus), position);
        if (XMVectorGetX(XMVector3LengthSq(enemyLook)) > .01f)
        {
            // Blend viewing directions, not distant world positions: keep the player visible.
            for (float scale : {1.f,.75f,.5f,.25f})
            {
                Camera composed = camera;
                const auto direction = XMVector3Normalize(XMVectorLerp(look, XMVector3Normalize(enemyLook), m_combatLookBlend * scale));
                aim(composed, position, direction);
                if (fullBodyVisible(composed)) { camera = composed; break; }
            }
        }
    }
    m_characterFullyVisible = fullBodyVisible(camera);
    if (m_manualCameraActive)
    {
        CaptureManualOrbit(camera, focus);
    }
}

DirectX::XMFLOAT3 ThirdPersonCameraController::SlideCamera(
    const DirectX::XMFLOAT3& start, const DirectX::XMFLOAT3& destination,
    const PhysicsWorld& world, ColliderId ignoredColliderId) const
{
    using namespace DirectX;
    auto position = XMLoadFloat3(&start);
    auto remaining = XMVectorSubtract(XMLoadFloat3(&destination), position);
    const auto extent = XMVectorReplicate(ActiveCollisionRadius());
    // Resolve several surfaces so inside corners stop only the blocked components.
    for (int iteration = 0; iteration < 3; ++iteration)
    {
        const float length = XMVectorGetX(XMVector3Length(remaining));
        if (length < 0.001f) break;
        AxisAlignedBoundingBox box{};
        XMStoreFloat3(&box.minimum, XMVectorSubtract(position, extent));
        XMStoreFloat3(&box.maximum, XMVectorAdd(position, extent));
        XMFLOAT3 origin{}, direction{}, displacement{};
        XMStoreFloat3(&origin, position);
        XMStoreFloat3(&direction, XMVectorScale(remaining, 1.0f / length));
        XMStoreFloat3(&displacement, remaining);
        float safeDistance = length;
        const bool blocked = FindSafeCameraDistance(origin, direction, length,
            world, ignoredColliderId, safeDistance);
        position = XMVectorAdd(position, XMVectorScale(XMLoadFloat3(&direction), safeDistance));
        if (!blocked) break;

        PhysicsSweepHit hit{};
        // SweepAabb supplies exact normals for the stage's axis-aligned buildings.
        // The conservative query above also covers OBBs: never slide using a later surface.
        if (!world.SweepAabb(box, displacement, hit, ignoredColliderId,
            ToCollisionMask(CollisionLayer::World)) ||
            hit.collision.distance > safeDistance + m_collisionPadding + 0.02f) break;
        remaining = XMVectorScale(remaining, (std::max)(0.0f, 1.0f - safeDistance / length));
        const auto normal = XMLoadFloat3(&hit.collision.normal);
        const float inward = XMVectorGetX(XMVector3Dot(remaining, normal));
        if (inward >= -0.00001f) break;
        remaining = XMVectorSubtract(remaining, XMVectorScale(normal, inward));
    }
    XMFLOAT3 result{};
    XMStoreFloat3(&result, position);
    return result;
}
