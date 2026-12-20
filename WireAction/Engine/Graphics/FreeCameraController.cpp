#include "FreeCameraController.h"

#include <Windows.h>
#include <DirectXMath.h>

#include "Camera.h"
#include "../Input/Input.h"

void FreeCameraController::Update(
    Camera& camera,
    Input& input,
    float deltaSeconds)
{
    // 右クリック開始時にマウスを固定
    if (input.IsKeyPressed(VK_RBUTTON))
    {
        input.SetMouseCaptured(true);
    }

    // 右クリック終了時に固定解除
    if (input.IsKeyReleased(VK_RBUTTON))
    {
        input.SetMouseCaptured(false);
    }

    // マウスで視点回転
    if (input.IsMouseCaptured())
    {
        const float sensitivityRadians =
            DirectX::XMConvertToRadians(
                m_mouseSensitivityDegrees);

        camera.Rotate(
            input.GetMouseDeltaX() *
            sensitivityRadians,

            -input.GetMouseDeltaY() *
            sensitivityRadians);
    }

    // 1フレーム分の移動距離
    const float moveDistance =
        m_moveSpeed * deltaSeconds;

    float forwardMovement = 0.0f;
    float rightMovement = 0.0f;
    float upMovement = 0.0f;

    if (input.IsKeyDown('W'))
    {
        forwardMovement += moveDistance;
    }

    if (input.IsKeyDown('S'))
    {
        forwardMovement -= moveDistance;
    }

    if (input.IsKeyDown('D'))
    {
        rightMovement += moveDistance;
    }

    if (input.IsKeyDown('A'))
    {
        rightMovement -= moveDistance;
    }

    if (input.IsKeyDown('Q'))
    {
        upMovement += moveDistance;
    }

    if (input.IsKeyDown('E'))
    {
        upMovement -= moveDistance;
    }

    camera.MoveLocal(
        forwardMovement,
        rightMovement,
        upMovement);
}

void FreeCameraController::SetMoveSpeed(
    float moveSpeed)
{
    if (moveSpeed >= 0.0f)
    {
        m_moveSpeed = moveSpeed;
    }
}

void FreeCameraController::SetMouseSensitivity(
    float degreesPerPixel)
{
    if (degreesPerPixel >= 0.0f)
    {
        m_mouseSensitivityDegrees =
            degreesPerPixel;
    }
}
