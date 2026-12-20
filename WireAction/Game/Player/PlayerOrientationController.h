#pragma once

class Rigidbody;
class Transform;

/**
 * @brief プレイヤーの向きを移動方向へ滑らかに合わせます。
 */
class PlayerOrientationController
{
public:
    void OnGroundTakeoff() { m_takeoffRemaining = takeoffTurnDuration; }
    void Reset() { m_takeoffRemaining = 0.f; }

    /**
     * @brief Rigidbodyの速度を基準に向きを更新します。
     */
    void Update(
        Transform& transform,
        const Rigidbody& rigidbody,
        float deltaSeconds);

    /**
     * @brief 向きを変える速さを設定します。
     */
    void SetRotationSpeed(
        float rotationSpeed);

    /**
     * @brief この速度未満では向きを変更しません。
     */
    void SetMinimumSpeed(
        float minimumSpeed);

private:
    static constexpr float takeoffTurnDuration = .16f;
    float m_takeoffRemaining = 0.f;

    // 数値が大きいほど素早く進行方向へ向く
    float m_rotationSpeed = 10.0f;

    // 停止中の細かな向きの振動を防ぐ
    float m_minimumSpeed = 0.5f;
};
