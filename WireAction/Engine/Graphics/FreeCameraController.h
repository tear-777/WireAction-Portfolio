#pragma once

class Camera;
class Input;

/**
 * @brief デバッグ用フリーカメラを操作します。
 */
class FreeCameraController
{
public:
    /**
     * @brief 入力に基づいてカメラを更新します。
     */
    void Update(
        Camera& camera,
        Input& input,
        float deltaSeconds);

    void SetMoveSpeed(float moveSpeed);

    /**
     * @brief マウス感度を1ピクセル当たりの度数で設定します。
     */
    void SetMouseSensitivity(
        float degreesPerPixel);

private:
    float m_moveSpeed = 2.0f;
    float m_mouseSensitivityDegrees = 0.15f;
};