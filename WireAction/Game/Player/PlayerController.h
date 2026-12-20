#pragma once

class Camera;
class Input;
class Rigidbody;

/**
 * @brief プレイヤーの移動入力をRigidbodyへ反映します。
 */
class PlayerController
{
public:
    void OnLanded(Rigidbody& rigidbody);
    void UpdateInput(
        const Input& input,
        const Camera& camera, bool allowJump = true);

    /**
     * @brief 固定時間更新で移動加速度を適用します。
     */
    // Returns true on the physics tick that applies a normal jump.
    bool FixedUpdate(
        Rigidbody& rigidbody,
        float fixedDeltaSeconds, bool allowAirMovement = true, bool allowGroundMovement = true);

    void SetMoveSpeed(
        float moveSpeed);

    void SetJumpSpeed(
        float jumpSpeed);

    void SetGroundAcceleration(
        float acceleration);

    void SetAirAcceleration(
        float acceleration);

    /**
     * @brief ジャンプ直後の離陸アシスト受付時間内か返します。
     */
    bool IsWithinJumpLaunchWindow() const;

    /**
     * @brief ジャンプ離陸アシストの受付時間を設定します。
     */
    void SetJumpLaunchWindowDuration(
        float durationSeconds);

    float GetMoveSpeed() const;
    float GetJumpSpeed() const;

private:
    float m_landingBrakeRemaining = 0.0f;
    bool m_groundMovementSuspended = false;

    float m_moveDirectionX = 0.0f;
    float m_moveDirectionZ = 0.0f;

    float m_moveSpeed = 3.0f;
    float m_jumpSpeed = 5.0f;

    float m_groundAcceleration = 30.0f;
    float m_airAcceleration = 8.0f;

    // ジャンプ開始後、離陸アシストを許可する残り時間
    float m_jumpLaunchWindowRemaining =
        0.0f;

    // ジャンプ開始後に離陸アシストを許可する時間
    float m_jumpLaunchWindowDuration =
        0.25f;

    bool m_jumpRequested = false;
};
