#include "PlayerController.h"

#include <algorithm>
#include <cmath>
#include <Windows.h>

#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/Rigidbody.h"

void PlayerController::OnLanded(Rigidbody& rigidbody)
{
    auto velocity = rigidbody.GetVelocity();
    const float speed = std::hypot(velocity.x, velocity.z);
    if (speed <= m_moveSpeed) return;
    // Absorb the excess at contact, then retain a short, controllable skid.
    const float landingSpeed = (std::max)(m_moveSpeed, 12.0f);
    if (speed > landingSpeed)
    {
        velocity.x *= landingSpeed / speed;
        velocity.z *= landingSpeed / speed;
        rigidbody.SetVelocity(velocity);
    }
    m_landingBrakeRemaining = 0.2f;
}

void PlayerController::UpdateInput(
    const Input& input,
    const Camera& camera, bool allowJump)
{
    const float localMoveX = input.GetMoveX();
    const float localMoveZ = input.GetMoveY();

    const DirectX::XMFLOAT3 cameraForward =
        camera.GetForwardDirection();

    float forwardX =
        cameraForward.x;

    float forwardZ =
        cameraForward.z;

    const float forwardLengthSquared =
        forwardX * forwardX +
        forwardZ * forwardZ;

    constexpr float epsilon =
        0.000001f;

    if (forwardLengthSquared > epsilon)
    {
        const float inverseLength =
            1.0f /
            std::sqrt(
                forwardLengthSquared);

        forwardX *= inverseLength;
        forwardZ *= inverseLength;
    }
    else
    {
        forwardX = 0.0f;
        forwardZ = 1.0f;
    }

    // カメラの右方向
    const float rightX =
        forwardZ;

    const float rightZ =
        -forwardX;

    // カメラの向きを基準に移動方向を作成
    m_moveDirectionX =
        rightX * localMoveX +
        forwardX * localMoveZ;

    m_moveDirectionZ =
        rightZ * localMoveX +
        forwardZ * localMoveZ;

    const float moveLengthSquared =
        m_moveDirectionX *
        m_moveDirectionX +
        m_moveDirectionZ *
        m_moveDirectionZ;

    // 斜め移動が速くなりすぎないように正規化
    if (moveLengthSquared > 1.0f)
    {
        const float inverseLength =
            1.0f /
            std::sqrt(
                moveLengthSquared);

        m_moveDirectionX *=
            inverseLength;

        m_moveDirectionZ *=
            inverseLength;
    }

    // ジャンプ入力を予約する
    if (allowJump && input.IsKeyPressed(VK_SPACE))
    {
        m_jumpRequested = true;
    }
}

bool PlayerController::FixedUpdate(
    Rigidbody& rigidbody,
    float fixedDeltaSeconds, bool allowAirMovement, bool allowGroundMovement)
{
    if (fixedDeltaSeconds <= 0.0f)
    {
        return false;
    }

    // Releasing the wire on the ground returns to the same short landing brake.
    if (allowGroundMovement && m_groundMovementSuspended && rigidbody.IsGrounded())
        OnLanded(rigidbody);
    m_groundMovementSuspended = !allowGroundMovement;
    if (!allowGroundMovement) m_landingBrakeRemaining = 0.0f;
    // ジャンプ直後の離陸アシスト受付時間を減らす
    m_jumpLaunchWindowRemaining =
        (std::max)(
            0.0f,
            m_jumpLaunchWindowRemaining -
            fixedDeltaSeconds);

    DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();

    const float inputLengthSquared =
        m_moveDirectionX *
        m_moveDirectionX +
        m_moveDirectionZ *
        m_moveDirectionZ;

    const bool hasMoveInput =
        inputLengthSquared >
        0.000001f;

    const bool grounded =
        rigidbody.IsGrounded();
    if (!grounded) m_landingBrakeRemaining = 0.0f;

    if (grounded && allowGroundMovement)
    {
        // -----------------------------------------
        // 地上移動
        // -----------------------------------------

        // 入力方向の目標速度
        const float targetVelocityX =
            m_moveDirectionX *
            m_moveSpeed;

        const float targetVelocityZ =
            m_moveDirectionZ *
            m_moveSpeed;

        float velocityChangeX =
            targetVelocityX -
            velocity.x;

        float velocityChangeZ =
            targetVelocityZ -
            velocity.z;

        const float changeLengthSquared =
            velocityChangeX *
            velocityChangeX +
            velocityChangeZ *
            velocityChangeZ;

        const float maximumChange =
            m_groundAcceleration * fixedDeltaSeconds +
            ((std::max)(m_groundAcceleration, 90.0f) - m_groundAcceleration) *
            (std::min)(fixedDeltaSeconds, m_landingBrakeRemaining);
        m_landingBrakeRemaining = (std::max)(0.0f, m_landingBrakeRemaining - fixedDeltaSeconds);

        // 1回の物理更新で変化できる速度を制限
        if (changeLengthSquared >
            maximumChange * maximumChange)
        {
            const float changeLength =
                std::sqrt(
                    changeLengthSquared);

            if (changeLength >
                0.000001f)
            {
                const float scale =
                    maximumChange /
                    changeLength;

                velocityChangeX *= scale;
                velocityChangeZ *= scale;
            }
        }

        velocity.x +=
            velocityChangeX;

        velocity.z +=
            velocityChangeZ;
    }
    else if (!grounded && hasMoveInput && allowAirMovement)
    {
        // -----------------------------------------
        // 空中移動
        // -----------------------------------------

        // 現在の慣性を残しながら入力方向へ少しずつ加速する
        velocity.x +=
            m_moveDirectionX *
            m_airAcceleration *
            fixedDeltaSeconds;

        velocity.z +=
            m_moveDirectionZ *
            m_airAcceleration *
            fixedDeltaSeconds;
    }

    // -----------------------------------------
    // ジャンプ
    // -----------------------------------------

    const bool jumped = m_jumpRequested && grounded;
    if (jumped)
    {
        velocity.y =
            m_jumpSpeed;

        rigidbody.SetGrounded(
            false);

        // ジャンプを開始した瞬間から短時間だけワイヤーの離陸アシストを許可する
        m_jumpLaunchWindowRemaining =
            m_jumpLaunchWindowDuration;
    }

    rigidbody.SetVelocity(
        velocity);

    // ジャンプ入力は1回処理したら解除
    m_jumpRequested = false;
    return jumped;
}

void PlayerController::SetMoveSpeed(
    float moveSpeed)
{
    if (moveSpeed >= 0.0f)
    {
        m_moveSpeed =
            moveSpeed;
    }
}

void PlayerController::SetJumpSpeed(
    float jumpSpeed)
{
    if (jumpSpeed >= 0.0f)
    {
        m_jumpSpeed =
            jumpSpeed;
    }
}

void PlayerController::SetGroundAcceleration(
    float acceleration)
{
    if (acceleration >= 0.0f)
    {
        m_groundAcceleration =
            acceleration;
    }
}

void PlayerController::SetAirAcceleration(
    float acceleration)
{
    if (acceleration >= 0.0f)
    {
        m_airAcceleration =
            acceleration;
    }
}

void PlayerController::SetJumpLaunchWindowDuration(
    float durationSeconds)
{
    m_jumpLaunchWindowDuration =
        (std::max)(
            0.0f,
            durationSeconds);
}

float PlayerController::GetMoveSpeed() const
{
    return m_moveSpeed;
}

float PlayerController::GetJumpSpeed() const
{
    return m_jumpSpeed;
}

bool PlayerController::
IsWithinJumpLaunchWindow() const
{
    return
        m_jumpLaunchWindowRemaining >
        0.0f;
}
