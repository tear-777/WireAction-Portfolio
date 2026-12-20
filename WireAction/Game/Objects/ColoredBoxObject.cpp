#include "ColoredBoxObject.h"

#include <cstdint>
#include <iterator>

#include "../../Engine/Graphics/BasicShader.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Graphics/VertexTypes.h"

ColoredBoxObject::ColoredBoxObject(
    const DirectX::XMFLOAT3& position,
    const DirectX::XMFLOAT3& size,
    const DirectX::XMFLOAT4& color)
    : m_initialPosition(position),
    m_size(size),
    m_color(color)
{
}

bool ColoredBoxObject::Initialize()
{
    if (m_size.x <= 0.0f ||
        m_size.y <= 0.0f ||
        m_size.z <= 0.0f)
    {
        return false;
    }

    m_transform.SetPosition(
        m_initialPosition.x,
        m_initialPosition.y,
        m_initialPosition.z);

    m_transform.SetRotation(
        0.0f,
        0.0f,
        0.0f);

    m_transform.SetScale(
        m_size.x,
        m_size.y,
        m_size.z);

    // すべての頂点へ同じ色を設定する
    const VertexPositionColor vertices[]
    {
        {
            -0.5f, -0.5f, -0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
            -0.5f,  0.5f, -0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
             0.5f,  0.5f, -0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
             0.5f, -0.5f, -0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },

        {
            -0.5f, -0.5f, 0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
            -0.5f,  0.5f, 0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
             0.5f,  0.5f, 0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        },
        {
             0.5f, -0.5f, 0.5f,
            m_color.x, m_color.y,
            m_color.z, m_color.w
        }
    };

    const std::uint32_t indices[]
    {
        // 前面
        0, 1, 2,
        0, 2, 3,

        // 背面
        4, 6, 5,
        4, 7, 6,

        // 左面
        4, 5, 1,
        4, 1, 0,

        // 右面
        3, 2, 6,
        3, 6, 7,

        // 上面
        1, 5, 6,
        1, 6, 2,

        // 下面
        4, 0, 3,
        4, 3, 7
    };

    return m_mesh.Initialize(
        vertices,
        static_cast<UINT>(
            std::size(vertices)),
        static_cast<UINT>(
            sizeof(VertexPositionColor)),
        indices,
        static_cast<UINT>(
            std::size(indices)));
}

void ColoredBoxObject::Update(
    float)
{
    // 固定されたステージ表示なので更新処理はない
}

void ColoredBoxObject::Draw(
    const Camera& camera)
{
    const DirectX::XMMATRIX world =
        m_transform.GetWorldMatrix();

    const DirectX::XMMATRIX view =
        camera.GetViewMatrix();

    const DirectX::XMMATRIX projection =
        camera.GetProjectionMatrix();

    BasicShader::Bind();

    BasicShader::SetWorldViewProjection(
        world *
        view *
        projection, world, camera.GetDistanceFog());

    m_mesh.Draw();
}

void ColoredBoxObject::Shutdown()
{
    m_mesh.Shutdown();
}
