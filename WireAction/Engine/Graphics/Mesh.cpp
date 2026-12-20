#include "Mesh.h"
#include "MeshData.h"

#include <limits>

#include "../Core/HResult.h"
#include "Renderer.h"

Mesh::~Mesh()
{
    Shutdown();
}

bool Mesh::Initialize(
    const void* vertices,
    UINT vertexCount,
    UINT vertexStride,
    const std::uint32_t* indices,
    UINT indexCount)
{
    Shutdown();

    if (vertices == nullptr ||
        indices == nullptr ||
        vertexCount == 0 ||
        vertexStride == 0 ||
        indexCount == 0)
    {
        return false;
    }

    // UINTの範囲を超えるサイズになることを防ぐ
    if (vertexCount >
        (std::numeric_limits<UINT>::max)() /
        vertexStride)
    {
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        return false;
    }

    m_vertexCount = vertexCount;
    m_indexCount = indexCount;
    m_vertexStride = vertexStride;

    // 頂点バッファの設定
    D3D11_BUFFER_DESC
        vertexBufferDescription{};

    vertexBufferDescription.ByteWidth =
        vertexCount * vertexStride;

    vertexBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    vertexBufferDescription.BindFlags =
        D3D11_BIND_VERTEX_BUFFER;

    vertexBufferDescription.CPUAccessFlags = 0;
    vertexBufferDescription.MiscFlags = 0;
    vertexBufferDescription.StructureByteStride = 0;

    D3D11_SUBRESOURCE_DATA
        vertexInitialData{};

    vertexInitialData.pSysMem = vertices;

    const HRESULT vertexBufferResult =
        device->CreateBuffer(
            &vertexBufferDescription,
            &vertexInitialData,
            m_vertexBuffer.GetAddressOf());

    if (!DX_CHECK(
        vertexBufferResult,
        "ID3D11Device::CreateBuffer "
        "for vertex buffer"))
    {
        Shutdown();
        return false;
    }

    // インデックスバッファの設定
    D3D11_BUFFER_DESC
        indexBufferDescription{};

    indexBufferDescription.ByteWidth =
        indexCount *
        static_cast<UINT>(
            sizeof(std::uint32_t));

    indexBufferDescription.Usage =
        D3D11_USAGE_DEFAULT;

    indexBufferDescription.BindFlags =
        D3D11_BIND_INDEX_BUFFER;

    indexBufferDescription.CPUAccessFlags = 0;
    indexBufferDescription.MiscFlags = 0;
    indexBufferDescription.StructureByteStride = 0;

    D3D11_SUBRESOURCE_DATA
        indexInitialData{};

    indexInitialData.pSysMem = indices;

    const HRESULT indexBufferResult =
        device->CreateBuffer(
            &indexBufferDescription,
            &indexInitialData,
            m_indexBuffer.GetAddressOf());

    if (!DX_CHECK(
        indexBufferResult,
        "ID3D11Device::CreateBuffer "
        "for index buffer"))
    {
        Shutdown();
        return false;
    }

    return true;
}

void Mesh::Draw() const
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !m_vertexBuffer ||
        !m_indexBuffer ||
        m_indexCount == 0)
    {
        return;
    }

    const UINT offset = 0;

    ID3D11Buffer* vertexBuffers[]
    {
        m_vertexBuffer.Get()
    };

    context->IASetVertexBuffers(
        0,
        1,
        vertexBuffers,
        &m_vertexStride,
        &offset);

    context->IASetIndexBuffer(
        m_indexBuffer.Get(),
        DXGI_FORMAT_R32_UINT,
        0);

    context->IASetPrimitiveTopology(
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    context->DrawIndexed(
        m_indexCount,
        0,
        0);
}

void Mesh::Shutdown()
{
    m_indexBuffer.Reset();
    m_vertexBuffer.Reset();

    m_vertexCount = 0;
    m_indexCount = 0;
    m_vertexStride = 0;
}

UINT Mesh::GetVertexCount() const
{
    return m_vertexCount;
}

UINT Mesh::GetIndexCount() const
{
    return m_indexCount;
}

bool Mesh::Initialize(
    const MeshData& meshData)
{
    if (meshData.IsEmpty())
    {
        return false;
    }

    if (meshData.vertices.size() >
        (std::numeric_limits<UINT>::max)() ||
        meshData.indices.size() >
        (std::numeric_limits<UINT>::max)())
    {
        return false;
    }

    return Initialize(
        meshData.vertices.data(),
        static_cast<UINT>(
            meshData.vertices.size()),
        static_cast<UINT>(
            sizeof(VertexPositionNormalTexture)),
        meshData.indices.data(),
        static_cast<UINT>(
            meshData.indices.size()));
}
bool Mesh::UpdateVertices(const void* vertices,UINT count,UINT stride)
{
    auto* context=Renderer::GetDeviceContext();
    if(!vertices || !context || !m_vertexBuffer || count!=m_vertexCount || stride!=m_vertexStride) return false;
    context->UpdateSubresource(m_vertexBuffer.Get(),0,nullptr,vertices,0,0);
    return true;
}
