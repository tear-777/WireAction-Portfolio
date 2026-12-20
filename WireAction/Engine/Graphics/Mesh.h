#pragma once

#include <cstdint>

#include <d3d11.h>
#include <wrl/client.h>

struct MeshData;

/**
 * @brief 頂点バッファとインデックスバッファを管理します。
 */
class Mesh
{
public:
    Mesh() = default;
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    /**
     * @brief 任意形式の頂点配列からMeshを作成します。
     */
    bool Initialize(
        const void* vertices,
        UINT vertexCount,
        UINT vertexStride,
        const std::uint32_t* indices,
        UINT indexCount);

    /**
     * @brief モデル用MeshDataからMeshを作成します。
     */
    bool Initialize(
        const MeshData& meshData);

    bool UpdateVertices(const void* vertices, UINT count, UINT stride);
    void Draw() const;
    void Shutdown();

    UINT GetVertexCount() const;
    UINT GetIndexCount() const;

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer>
        m_vertexBuffer;

    Microsoft::WRL::ComPtr<ID3D11Buffer>
        m_indexBuffer;

    UINT m_vertexCount = 0;
    UINT m_indexCount = 0;
    UINT m_vertexStride = 0;
};