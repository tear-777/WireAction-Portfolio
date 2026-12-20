#include "DebugRenderer.h"

#include <cstring>
#include <limits>

#include "../Core/HResult.h"
#include "../Physics/CollisionTypes.h"
#include "BasicShader.h"
#include "Camera.h"
#include "Renderer.h"

DebugRenderer::~DebugRenderer()
{
    Shutdown();
}

bool DebugRenderer::Initialize(
    std::size_t maximumVertexCount)
{
    Shutdown();

    if (maximumVertexCount < 2)
    {
        return false;
    }

    if (maximumVertexCount >
        (std::numeric_limits<UINT>::max)() /
        sizeof(VertexPositionColor))
    {
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        return false;
    }

    D3D11_BUFFER_DESC bufferDescription{};

    bufferDescription.ByteWidth =
        static_cast<UINT>(
            maximumVertexCount *
            sizeof(VertexPositionColor));

    bufferDescription.Usage =
        D3D11_USAGE_DYNAMIC;

    bufferDescription.BindFlags =
        D3D11_BIND_VERTEX_BUFFER;

    bufferDescription.CPUAccessFlags =
        D3D11_CPU_ACCESS_WRITE;

    bufferDescription.MiscFlags = 0;
    bufferDescription.StructureByteStride = 0;

    const HRESULT result =
        device->CreateBuffer(
            &bufferDescription,
            nullptr,
            m_vertexBuffer.GetAddressOf());

    if (!DX_CHECK(
        result,
        "ID3D11Device::CreateBuffer "
        "for DebugRenderer"))
    {
        Shutdown();
        return false;
    }

    m_maximumVertexCount =
        maximumVertexCount;

    m_vertices.reserve(
        maximumVertexCount);

    return true;
}

void DebugRenderer::AddLine(
    const DirectX::XMFLOAT3& start,
    const DirectX::XMFLOAT3& end,
    const DirectX::XMFLOAT4& color)
{
    if (!m_vertexBuffer)
    {
        return;
    }

    if (m_vertices.size() + 2 >
        m_maximumVertexCount)
    {
        return;
    }

    m_vertices.push_back(
        VertexPositionColor
        {
            start.x,
            start.y,
            start.z,

            color.x,
            color.y,
            color.z,
            color.w
        });

    m_vertices.push_back(
        VertexPositionColor
        {
            end.x,
            end.y,
            end.z,

            color.x,
            color.y,
            color.z,
            color.w
        });
}

void DebugRenderer::AddBox(
    const DirectX::XMFLOAT3& minimum,
    const DirectX::XMFLOAT3& maximum,
    const DirectX::XMFLOAT4& color)
{
    const DirectX::XMFLOAT3 corners[]
    {
        {
            minimum.x,
            minimum.y,
            minimum.z
        },
        {
            maximum.x,
            minimum.y,
            minimum.z
        },
        {
            maximum.x,
            maximum.y,
            minimum.z
        },
        {
            minimum.x,
            maximum.y,
            minimum.z
        },
        {
            minimum.x,
            minimum.y,
            maximum.z
        },
        {
            maximum.x,
            minimum.y,
            maximum.z
        },
        {
            maximum.x,
            maximum.y,
            maximum.z
        },
        {
            minimum.x,
            maximum.y,
            maximum.z
        }
    };

    // 手前側の4辺
    AddLine(
        corners[0],
        corners[1],
        color);

    AddLine(
        corners[1],
        corners[2],
        color);

    AddLine(
        corners[2],
        corners[3],
        color);

    AddLine(
        corners[3],
        corners[0],
        color);

    // 奥側の4辺
    AddLine(
        corners[4],
        corners[5],
        color);

    AddLine(
        corners[5],
        corners[6],
        color);

    AddLine(
        corners[6],
        corners[7],
        color);

    AddLine(
        corners[7],
        corners[4],
        color);

    // 手前側と奥側を接続
    AddLine(
        corners[0],
        corners[4],
        color);

    AddLine(
        corners[1],
        corners[5],
        color);

    AddLine(
        corners[2],
        corners[6],
        color);

    AddLine(
        corners[3],
        corners[7],
        color);
}

void DebugRenderer::AddBox(
    const OrientedBoundingBox& box,
    const DirectX::XMFLOAT4& color)
{
    const DirectX::XMVECTOR center =
        DirectX::XMLoadFloat3(
            &box.center);

    const DirectX::XMVECTOR orientation =
        DirectX::XMQuaternionNormalize(
            DirectX::XMLoadFloat4(
                &box.orientation));

    // OBBの中心を原点とした8頂点
    const DirectX::XMFLOAT3 localCorners[]
    {
        {
            -box.extents.x,
            -box.extents.y,
            -box.extents.z
        },
        {
             box.extents.x,
            -box.extents.y,
            -box.extents.z
        },
        {
             box.extents.x,
             box.extents.y,
            -box.extents.z
        },
        {
            -box.extents.x,
             box.extents.y,
            -box.extents.z
        },
        {
            -box.extents.x,
            -box.extents.y,
             box.extents.z
        },
        {
             box.extents.x,
            -box.extents.y,
             box.extents.z
        },
        {
             box.extents.x,
             box.extents.y,
             box.extents.z
        },
        {
            -box.extents.x,
             box.extents.y,
             box.extents.z
        }
    };

    DirectX::XMFLOAT3 worldCorners[8]{};

    for (int index = 0;
        index < 8;
        ++index)
    {
        const DirectX::XMVECTOR localCorner =
            DirectX::XMLoadFloat3(
                &localCorners[index]);

        // Quaternionによって頂点を回転
        const DirectX::XMVECTOR rotatedCorner =
            DirectX::XMVector3Rotate(
                localCorner,
                orientation);

        // 回転後の頂点へOBBの中心位置を加算
        const DirectX::XMVECTOR worldCorner =
            DirectX::XMVectorAdd(
                rotatedCorner,
                center);

        DirectX::XMStoreFloat3(
            &worldCorners[index],
            worldCorner);
    }

    // 手前側の4辺
    AddLine(
        worldCorners[0],
        worldCorners[1],
        color);

    AddLine(
        worldCorners[1],
        worldCorners[2],
        color);

    AddLine(
        worldCorners[2],
        worldCorners[3],
        color);

    AddLine(
        worldCorners[3],
        worldCorners[0],
        color);

    // 奥側の4辺
    AddLine(
        worldCorners[4],
        worldCorners[5],
        color);

    AddLine(
        worldCorners[5],
        worldCorners[6],
        color);

    AddLine(
        worldCorners[6],
        worldCorners[7],
        color);

    AddLine(
        worldCorners[7],
        worldCorners[4],
        color);

    // 手前側と奥側を接続
    AddLine(
        worldCorners[0],
        worldCorners[4],
        color);

    AddLine(
        worldCorners[1],
        worldCorners[5],
        color);

    AddLine(
        worldCorners[2],
        worldCorners[6],
        color);

    AddLine(
        worldCorners[3],
        worldCorners[7],
        color);
}

void DebugRenderer::Draw(
    const Camera& camera)
{
    if (!m_vertexBuffer ||
        m_vertices.empty())
    {
        return;
    }

    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr)
    {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE mappedResource{};

    const HRESULT mapResult =
        context->Map(
            m_vertexBuffer.Get(),
            0,
            D3D11_MAP_WRITE_DISCARD,
            0,
            &mappedResource);

    if (!DX_CHECK(
        mapResult,
        "ID3D11DeviceContext::Map "
        "for DebugRenderer"))
    {
        Clear();
        return;
    }

    std::memcpy(
        mappedResource.pData,
        m_vertices.data(),
        m_vertices.size() *
        sizeof(VertexPositionColor));

    context->Unmap(
        m_vertexBuffer.Get(),
        0);

    const UINT stride =
        sizeof(VertexPositionColor);

    const UINT offset = 0;

    ID3D11Buffer* vertexBuffers[]
    {
        m_vertexBuffer.Get()
    };

    context->IASetVertexBuffers(
        0,
        1,
        vertexBuffers,
        &stride,
        &offset);

    // デバッグ線ではインデックスバッファを使わない
    context->IASetIndexBuffer(
        nullptr,
        DXGI_FORMAT_UNKNOWN,
        0);

    context->IASetPrimitiveTopology(
        D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

    const DirectX::XMMATRIX viewProjection =
        camera.GetViewMatrix() *
        camera.GetProjectionMatrix();

    // デバッグ頂点はすでにワールド座標なので
    // World行列は単位行列として扱う
    BasicShader::SetWorldViewProjection(
        viewProjection);

    BasicShader::Bind();

    context->Draw(
        static_cast<UINT>(
            m_vertices.size()),
        0);

    // 次のフレームに備えて登録済みの線を削除
    Clear();
}

void DebugRenderer::Clear()
{
    m_vertices.clear();
}

void DebugRenderer::Shutdown()
{
    Clear();

    m_vertices.shrink_to_fit();

    m_vertexBuffer.Reset();

    m_maximumVertexCount = 0;
}