#pragma once

#include <cstddef>
#include <vector>

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

#include "VertexTypes.h"

class Camera;
struct OrientedBoundingBox;

/**
 * @brief 当たり判定確認用の線を描画します。
 */
class DebugRenderer
{
public:
    DebugRenderer() = default;
    ~DebugRenderer();

    DebugRenderer(const DebugRenderer&) = delete;
    DebugRenderer& operator=(const DebugRenderer&) = delete;

    /**
     * @brief 動的頂点バッファを作成します。
     */
    bool Initialize(
        std::size_t maximumVertexCount = 4096);

    /**
     * @brief 線を追加します。
     */
    void AddLine(
        const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& end,
        const DirectX::XMFLOAT4& color);

    /**
     * @brief AABBの枠線を追加します。
     */
    void AddBox(
        const DirectX::XMFLOAT3& minimum,
        const DirectX::XMFLOAT3& maximum,
        const DirectX::XMFLOAT4& color);

    /**
    * @brief OBBの枠線を追加します。
    */
    void AddBox(
        const OrientedBoundingBox& box,
        const DirectX::XMFLOAT4& color);

    /**
     * @brief 登録された線を描画します。
     */
    void Draw(
        const Camera& camera);

    /**
     * @brief 登録された線を削除します。
     */
    void Clear();

    void Shutdown();

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer>
        m_vertexBuffer;

    std::vector<VertexPositionColor>
        m_vertices;

    std::size_t m_maximumVertexCount = 0;
};