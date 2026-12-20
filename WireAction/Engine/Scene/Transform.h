#pragma once

#include <DirectXMath.h>

/**
 * @brief オブジェクトの位置・回転・大きさを管理します。
 */
class Transform
{
public:
    void SetPosition(
        float x,
        float y,
        float z);

    void SetRotation(
        float pitch,
        float yaw,
        float roll);

    void SetScale(
        float x,
        float y,
        float z);

    void Translate(
        float x,
        float y,
        float z);

    void Rotate(
        float pitch,
        float yaw,
        float roll);

    const DirectX::XMFLOAT3& GetPosition() const;
    const DirectX::XMFLOAT3& GetRotation() const;
    const DirectX::XMFLOAT3& GetScale() const;

    /**
     * @brief World行列を作成します。
     */
    DirectX::XMMATRIX GetWorldMatrix() const;

private:
    DirectX::XMFLOAT3 m_position
    {
        0.0f,
        0.0f,
        0.0f
    };

    // x = Pitch、y = Yaw、z = Roll
    DirectX::XMFLOAT3 m_rotation
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_scale
    {
        1.0f,
        1.0f,
        1.0f
    };
};