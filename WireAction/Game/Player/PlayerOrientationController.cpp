#include "PlayerOrientationController.h"

#include <algorithm>
#include <cmath>

#include "../../Engine/Physics/Rigidbody.h"
#include "../../Engine/Scene/Transform.h"

void PlayerOrientationController::Update(
    Transform& transform,
    const Rigidbody& rigidbody,
    float deltaSeconds)
{
    if (deltaSeconds <= 0.0f)
    {
        return;
    }

    if (rigidbody.IsGrounded()) m_takeoffRemaining = 0.f;
    const float previousRemaining = m_takeoffRemaining;
    m_takeoffRemaining = (std::max)(0.f, m_takeoffRemaining - deltaSeconds);

    const DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();

    // 上下速度を除外して、水平方向だけを見る
    const float horizontalSpeedSquared =
        velocity.x * velocity.x +
        velocity.z * velocity.z;

    const float minimumSpeedSquared =
        m_minimumSpeed *
        m_minimumSpeed;

    // 停止中や低速時は向きを変更しない
    if (horizontalSpeedSquared == 0.f || horizontalSpeedSquared < minimumSpeedSquared)
    {
        return;
    }

    // +Zを正面として目標Yawを計算
    const float targetYaw =
        std::atan2(
            velocity.x,
            velocity.z);

    const DirectX::XMFLOAT3 currentRotation =
        transform.GetRotation();

    // -π～+πの最短角度を取得
    const float yawDifference =
        std::atan2(
            std::sin(
                targetYaw -
                currentRotation.y),

            std::cos(
                targetYaw -
                currentRotation.y));

    float yawStep;
    if (previousRemaining > 0.f) {
        // Use the fraction of the remaining turn traversed this frame, so the
        // body settles onto the live velocity heading at the end of takeoff.
        const auto weightRemaining = [](float seconds) {
            const float t = seconds / takeoffTurnDuration;
            return t*t*(2.f - t);
        };
        const float fraction = 1.f - weightRemaining(m_takeoffRemaining) / weightRemaining(previousRemaining);
        // A collision or steering reversal can change the target near the end.
        const float maxStep = 1.5f * DirectX::XM_PI * deltaSeconds / takeoffTurnDuration;
        yawStep = std::clamp(yawDifference * fraction, -maxStep, maxStep);
    } else {
        yawStep = yawDifference * (1.f - std::exp(-m_rotationSpeed * deltaSeconds));
    }

    // PitchとRollは維持し、Yawだけ更新
    transform.SetRotation(
        currentRotation.x,
        currentRotation.y + yawStep,
        currentRotation.z);
}

void PlayerOrientationController::SetRotationSpeed(
    float rotationSpeed)
{
    if (rotationSpeed >= 0.0f)
    {
        m_rotationSpeed =
            rotationSpeed;
    }
}

void PlayerOrientationController::SetMinimumSpeed(
    float minimumSpeed)
{
    if (minimumSpeed >= 0.0f)
    {
        m_minimumSpeed =
            minimumSpeed;
    }
}
