#pragma once

#include <DirectXMath.h>

/**
 * @brief 3D空間を飛ばすレイです。
 */
struct Ray
{
    DirectX::XMFLOAT3 origin
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 direction
    {
        0.0f,
        0.0f,
        1.0f
    };
};

/**
 * @brief 球形の当たり判定です。
 */
struct BoundingSphere
{
    DirectX::XMFLOAT3 center
    {
        0.0f,
        0.0f,
        0.0f
    };

    float radius = 0.5f;
};

/**
 * @brief 軸に平行な直方体です。
 */
struct AxisAlignedBoundingBox
{
    DirectX::XMFLOAT3 minimum
    {
        -0.5f,
        -0.5f,
        -0.5f
    };

    DirectX::XMFLOAT3 maximum
    {
        0.5f,
        0.5f,
        0.5f
    };
};

/**
 * @brief 回転可能な直方体です。
 */
struct OrientedBoundingBox
{
    // OBBの中心位置
    DirectX::XMFLOAT3 center
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 中心から各面までの半分の長さ
    DirectX::XMFLOAT3 extents
    {
        0.5f,
        0.5f,
        0.5f
    };

    // OBBの回転を表すQuaternion
    DirectX::XMFLOAT4 orientation
    {
        0.0f,
        0.0f,
        0.0f,
        1.0f
    };
};

/**
 * @brief レイの衝突結果です。
 */
struct RaycastHit
{
    bool hit = false;
    float distance = 0.0f;

    DirectX::XMFLOAT3 point
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 normal
    {
        0.0f,
        1.0f,
        0.0f
    };
};