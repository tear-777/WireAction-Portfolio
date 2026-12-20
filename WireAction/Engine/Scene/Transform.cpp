#include "Transform.h"

void Transform::SetPosition(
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

void Transform::SetRotation(
    float pitch,
    float yaw,
    float roll)
{
    m_rotation =
    {
        pitch,
        yaw,
        roll
    };
}

void Transform::SetScale(
    float x,
    float y,
    float z)
{
    m_scale =
    {
        x,
        y,
        z
    };
}

void Transform::Translate(
    float x,
    float y,
    float z)
{
    m_position.x += x;
    m_position.y += y;
    m_position.z += z;
}

void Transform::Rotate(
    float pitch,
    float yaw,
    float roll)
{
    m_rotation.x += pitch;
    m_rotation.y += yaw;
    m_rotation.z += roll;
}

const DirectX::XMFLOAT3&
Transform::GetPosition() const
{
    return m_position;
}

const DirectX::XMFLOAT3&
Transform::GetRotation() const
{
    return m_rotation;
}

const DirectX::XMFLOAT3&
Transform::GetScale() const
{
    return m_scale;
}

DirectX::XMMATRIX Transform::GetWorldMatrix() const
{
    const DirectX::XMMATRIX scale =
        DirectX::XMMatrixScaling(
            m_scale.x,
            m_scale.y,
            m_scale.z);

    const DirectX::XMMATRIX rotation =
        DirectX::XMMatrixRotationRollPitchYaw(
            m_rotation.x,
            m_rotation.y,
            m_rotation.z);

    const DirectX::XMMATRIX translation =
        DirectX::XMMatrixTranslation(
            m_position.x,
            m_position.y,
            m_position.z);

    // DirectXMathではScale→Rotation→Translation
    return scale * rotation * translation;
}