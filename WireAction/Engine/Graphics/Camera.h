#pragma once

#include <DirectXMath.h>
#include "DistanceFog.h"

/**
 * @brief 3D空間を表示するカメラです。
 */
class Camera
{
public:
    const DistanceFog& GetDistanceFog() const { return m_distanceFog; }
    void SetDistanceFog(const DistanceFog& fog) { m_distanceFog = fog; }
    /**
     * @brief カメラ位置を設定します。
     */
    void SetPosition(
        float x,
        float y,
        float z);

    /**
     * @brief カメラの注視点を設定します。
     */
    void SetTarget(
        float x,
        float y,
        float z);

    /**
     * @brief カメラの上方向を設定します。
     */
    void SetUpDirection(
        float x,
        float y,
        float z);

    /**
     * @brief 透視投影を設定します。
     */
    void SetPerspective(
        float fieldOfViewDegrees,
        float aspectRatio,
        float nearClip,
        float farClip);

    /**
     * @brief 視野角だけを変更します。
    */
    void SetAspectRatio(float aspect) { if (aspect > 0) m_aspectRatio = aspect; }

    void SetFieldOfView(
        float fieldOfViewDegrees);

    /**
     * @brief 現在の視野角を取得します。
     */
    float GetFieldOfView() const;

    /**
     * @brief ビュー行列を取得します。
     */
    DirectX::XMMATRIX
        GetViewMatrix() const;

    /**
     * @brief プロジェクション行列を取得します。
     */
    DirectX::XMMATRIX
        GetProjectionMatrix() const;

    /**
     * @brief カメラの現在位置を取得します。
     */
    DirectX::XMFLOAT3
        GetPosition() const;

    /**
     * @brief カメラの正面方向を取得します。
     *
     * 戻り値は正規化されています。
     */
    DirectX::XMFLOAT3
        GetForwardDirection() const;

    /**
     * @brief カメラの右方向を取得します。
    */
    DirectX::XMFLOAT3
        GetRightDirection() const;

    /**
     * @brief カメラの上方向を取得します。
     */
    DirectX::XMFLOAT3
        GetUpDirection() const;

    /**
     * @brief カメラと注視点を同時に移動します。
     */
    void Move(
        float x,
        float y,
        float z);

    /**
     * @brief カメラの向きを回転します。
     */
    void Rotate(
        float yawDelta,
        float pitchDelta);

    /**
     * @brief カメラの向きを基準に移動します。
     */
    void MoveLocal(
        float forwardDistance,
        float rightDistance,
        float upDistance);

private:
    DistanceFog m_distanceFog{};
    DirectX::XMFLOAT3 m_position
    {
        0.0f,
        0.0f,
        -3.0f
    };

    DirectX::XMFLOAT3 m_target
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_upDirection
    {
        0.0f,
        1.0f,
        0.0f
    };

    float m_fieldOfViewDegrees = 60.0f;
    float m_aspectRatio = 16.0f / 9.0f;
    float m_nearClip = 0.1f;
    float m_farClip = 100.0f;

    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
};
