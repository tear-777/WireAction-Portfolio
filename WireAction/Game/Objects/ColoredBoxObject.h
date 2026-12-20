#pragma once

#include <DirectXMath.h>

#include "../../Engine/Graphics/Mesh.h"
#include "../../Engine/Scene/GameObject.h"

/**
 * @brief 単色の直方体を描画するオブジェクトです。
 *
 * デモステージの床や建物表示に使用します。
 * Colliderは持たず、描画だけを担当します。
 */
class ColoredBoxObject final :
    public GameObject
{
public:
    ColoredBoxObject(
        const DirectX::XMFLOAT3& position,
        const DirectX::XMFLOAT3& size,
        const DirectX::XMFLOAT4& color);

    bool Initialize() override;

    void Update(
        float deltaSeconds) override;

    void Draw(
        const Camera& camera) override;

    void Shutdown() override;

private:
    DirectX::XMFLOAT3 m_initialPosition
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_size
    {
        1.0f,
        1.0f,
        1.0f
    };

    DirectX::XMFLOAT4 m_color
    {
        1.0f,
        1.0f,
        1.0f,
        1.0f
    };

    Mesh m_mesh;
};