#include "Camera.h"
#include <algorithm>
#include <cmath>

namespace
{
DirectX::XMVECTOR ViewUp(DirectX::FXMVECTOR forward, const DirectX::XMFLOAT3& up, float yaw)
{
    using namespace DirectX;
    const auto axis = XMLoadFloat3(&up);
    if (XMVectorGetX(XMVector3LengthSq(XMVector3Cross(axis, forward))) > 1.e-8f) return axis;
    // At the pole, keep the previous yaw's right axis so a top-down view is well-defined.
    return XMVector3Cross(forward, XMVectorSet(std::cos(yaw), 0, -std::sin(yaw), 0));
}
}

void Camera::SetPosition(
    float x,
    float y,
    float z)
{
    m_position =
    {
        x,
        y,
        z
    };
}

void Camera::SetTarget(
    float x,
    float y,
    float z)
{
    m_target =
    {
        x,
        y,
        z
    };

    const float directionX =
        m_target.x -
        m_position.x;

    const float directionY =
        m_target.y -
        m_position.y;

    const float directionZ =
        m_target.z -
        m_position.z;

    const float horizontalLength =
        std::sqrt(
            directionX * directionX +
            directionZ * directionZ);

    constexpr float epsilon =
        0.000001f;

    if (horizontalLength <= epsilon &&
        std::abs(directionY) <= epsilon)
    {
        return;
    }

    if (horizontalLength > epsilon)
        m_yaw = std::atan2(directionX, directionZ);
    // Positive DirectX pitch rotates the camera's +Z axis towards -Y.
    m_pitch = std::atan2(-directionY, horizontalLength);
}

void Camera::SetUpDirection(
    float x,
    float y,
    float z)
{
    const DirectX::XMVECTOR up =
        DirectX::XMVectorSet(
            x,
            y,
            z,
            0.0f);

    const float lengthSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector3LengthSq(
                up));

    constexpr float epsilon =
        0.000001f;

    if (lengthSquared <= epsilon)
    {
        return;
    }

    DirectX::XMStoreFloat3(
        &m_upDirection,
        DirectX::XMVector3Normalize(
            up));
}

void Camera::SetPerspective(
    float fieldOfViewDegrees,
    float aspectRatio,
    float nearClip,
    float farClip)
{
    m_fieldOfViewDegrees = fieldOfViewDegrees;
    m_aspectRatio = aspectRatio;
    m_nearClip = nearClip;
    m_farClip = farClip;
}

void Camera::SetFieldOfView(float fieldOfViewDegrees)
{
    // 0度や180度では正しい透視投影を作れない
    if (fieldOfViewDegrees <= 0.0f ||
        fieldOfViewDegrees >= 180.0f)
    {
        return;
    }

    m_fieldOfViewDegrees =
        fieldOfViewDegrees;
}

float Camera::GetFieldOfView() const
{
    return m_fieldOfViewDegrees;
}

void Camera::Move(
    float x,
    float y,
    float z)
{
    m_position.x += x;
    m_position.y += y;
    m_position.z += z;

    m_target.x += x;
    m_target.y += y;
    m_target.z += z;
}

void Camera::Rotate(
    float yawDelta,
    float pitchDelta)
{
    m_yaw += yawDelta;
    m_pitch += pitchDelta;

    const float maximumPitch =
        DirectX::XMConvertToRadians(89.0f);

    m_pitch = std::clamp(
        m_pitch,
        -maximumPitch,
        maximumPitch);
}

void Camera::MoveLocal(
    float forwardDistance,
    float rightDistance,
    float upDistance)
{
    // カメラの水平方向
    const DirectX::XMVECTOR forward =
        DirectX::XMVectorSet(
            std::sin(m_yaw),
            0.0f,
            std::cos(m_yaw),
            0.0f);

    // カメラの右方向
    const DirectX::XMVECTOR right =
        DirectX::XMVectorSet(
            std::cos(m_yaw),
            0.0f,
            -std::sin(m_yaw),
            0.0f);

    // ワールドの上方向
    const DirectX::XMVECTOR up =
        DirectX::XMVectorSet(
            0.0f,
            1.0f,
            0.0f,
            0.0f);

    // 前後方向の移動量
    DirectX::XMVECTOR movement =
        DirectX::XMVectorScale(
            forward,
            forwardDistance);

    // 左右方向を加算
    movement =
        DirectX::XMVectorAdd(
            movement,
            DirectX::XMVectorScale(
                right,
                rightDistance));

    // 上下方向を加算
    movement =
        DirectX::XMVectorAdd(
            movement,
            DirectX::XMVectorScale(
                up,
                upDistance));

    DirectX::XMVECTOR position =
        DirectX::XMLoadFloat3(&m_position);

    // 現在位置へ移動量を加算
    position =
        DirectX::XMVectorAdd(
            position,
            movement);

    DirectX::XMStoreFloat3(
        &m_position,
        position);
}

DirectX::XMMATRIX Camera::GetViewMatrix() const
{
    const DirectX::XMVECTOR position =
        DirectX::XMLoadFloat3(
            &m_position);

    const DirectX::XMMATRIX rotation =
        DirectX::XMMatrixRotationRollPitchYaw(
            m_pitch,
            m_yaw,
            0.0f);

    const DirectX::XMVECTOR defaultForward =
        DirectX::XMVectorSet(
            0.0f,
            0.0f,
            1.0f,
            0.0f);

    const DirectX::XMVECTOR forward =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3TransformNormal(
                defaultForward,
                rotation));

    // SetUpDirection()で設定された上方向を使用
    const auto upDirection = ViewUp(forward, m_upDirection, m_yaw);

    return DirectX::XMMatrixLookToLH(
        position,
        forward,
        upDirection);
}

DirectX::XMMATRIX Camera::GetProjectionMatrix() const
{
    return DirectX::XMMatrixPerspectiveFovLH(
        DirectX::XMConvertToRadians(
            m_fieldOfViewDegrees),
        m_aspectRatio,
        m_nearClip,
        m_farClip);
}

DirectX::XMFLOAT3
Camera::GetPosition() const
{
    return m_position;
}

DirectX::XMFLOAT3 Camera::GetForwardDirection() const
{
    const DirectX::XMMATRIX rotation =
        DirectX::XMMatrixRotationRollPitchYaw(
            m_pitch,
            m_yaw,
            0.0f);

    const DirectX::XMVECTOR defaultForward =
        DirectX::XMVectorSet(
            0.0f,
            0.0f,
            1.0f,
            0.0f);

    const DirectX::XMVECTOR forward =
        DirectX::XMVector3TransformNormal(
            defaultForward,
            rotation);

    DirectX::XMFLOAT3 result{};

    DirectX::XMStoreFloat3(
        &result,
        DirectX::XMVector3Normalize(
            forward));

    return result;
}

DirectX::XMFLOAT3 Camera::GetRightDirection() const
{
    const DirectX::XMFLOAT3
        forwardDirection =
        GetForwardDirection();

    const DirectX::XMVECTOR forward =
        DirectX::XMLoadFloat3(
            &forwardDirection);

    const auto up = ViewUp(forward, m_upDirection, m_yaw);

    const DirectX::XMVECTOR right =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3Cross(
                up,
                forward));

    DirectX::XMFLOAT3 result{};

    DirectX::XMStoreFloat3(
        &result,
        right);

    return result;
}

DirectX::XMFLOAT3 Camera::GetUpDirection() const
{
    const DirectX::XMFLOAT3
        forwardDirection =
        GetForwardDirection();

    const DirectX::XMVECTOR forward =
        DirectX::XMLoadFloat3(
            &forwardDirection);

    const auto configuredUp = ViewUp(forward, m_upDirection, m_yaw);

    const DirectX::XMVECTOR right =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3Cross(
                configuredUp,
                forward));

    // ForwardとRightの両方に直交するUpを作る
    const DirectX::XMVECTOR correctedUp =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3Cross(
                forward,
                right));

    DirectX::XMFLOAT3 result{};

    DirectX::XMStoreFloat3(
        &result,
        correctedUp);

    return result;
}
