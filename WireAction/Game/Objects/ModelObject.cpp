#include "ModelObject.h"

#include <limits>
#include <utility>

#include <DirectXMath.h>

#include "../../Engine/Graphics/LightingShader.h"
#include "../../Engine/Physics/Collision.h"

ModelObject::ModelObject(
    std::wstring modelPath,
    std::wstring texturePath)
    : m_modelPath(
        std::move(modelPath)),
    m_texturePath(
        std::move(texturePath))
{
}

bool ModelObject::Initialize()
{
    m_transform.SetPosition(
        0.0f,
        0.0f,
        0.0f);

    m_transform.SetRotation(
        0.0f,
        0.0f,
        0.0f);

    m_transform.SetScale(
        1.0f,
        1.0f,
        1.0f);

    m_rotationSpeed =
        DirectX::XMConvertToRadians(
            30.0f);

    return m_model.Initialize(
        m_modelPath.c_str(),
        m_texturePath.c_str());
}

void ModelObject::Update(
    float deltaSeconds)
{
    m_transform.Rotate(
        0.0f,
        m_rotationSpeed *
        deltaSeconds,
        0.0f);
}

void ModelObject::Draw(
    const Camera& camera)
{
    if (!m_model.IsInitialized())
    {
        return;
    }

    LightingShader::SetDirectionalLight(
        DirectX::XMFLOAT3(
            0.5f,
            -1.0f,
            0.5f),

        DirectX::XMFLOAT4(
            1.0f,
            1.0f,
            1.0f,
            1.0f),

        DirectX::XMFLOAT4(
            0.2f,
            0.2f,
            0.25f,
            1.0f));

    m_model.Draw(
        m_transform.GetWorldMatrix(),
        camera);
}

void ModelObject::Shutdown()
{
    m_model.Shutdown();
}

AxisAlignedBoundingBox
ModelObject::GetWorldBounds() const
{
    if (!m_model.IsInitialized())
    {
        return AxisAlignedBoundingBox{};
    }

    const AxisAlignedBoundingBox&
        localBounds =
        m_model.GetLocalBounds();

    const DirectX::XMMATRIX world =
        m_transform.GetWorldMatrix();

    const float largestFloat =
        (std::numeric_limits<float>::max)();

    DirectX::XMFLOAT3 worldMinimum
    {
        largestFloat,
        largestFloat,
        largestFloat
    };

    DirectX::XMFLOAT3 worldMaximum
    {
        -largestFloat,
        -largestFloat,
        -largestFloat
    };

    // ローカルAABBの8頂点
    const DirectX::XMFLOAT3 corners[]
    {
        {
            localBounds.minimum.x,
            localBounds.minimum.y,
            localBounds.minimum.z
        },
        {
            localBounds.maximum.x,
            localBounds.minimum.y,
            localBounds.minimum.z
        },
        {
            localBounds.minimum.x,
            localBounds.maximum.y,
            localBounds.minimum.z
        },
        {
            localBounds.maximum.x,
            localBounds.maximum.y,
            localBounds.minimum.z
        },
        {
            localBounds.minimum.x,
            localBounds.minimum.y,
            localBounds.maximum.z
        },
        {
            localBounds.maximum.x,
            localBounds.minimum.y,
            localBounds.maximum.z
        },
        {
            localBounds.minimum.x,
            localBounds.maximum.y,
            localBounds.maximum.z
        },
        {
            localBounds.maximum.x,
            localBounds.maximum.y,
            localBounds.maximum.z
        }
    };

    for (const DirectX::XMFLOAT3& corner :
        corners)
    {
        const DirectX::XMVECTOR
            localPosition =
            DirectX::XMLoadFloat3(
                &corner);

        const DirectX::XMVECTOR
            worldPosition =
            DirectX::XMVector3TransformCoord(
                localPosition,
                world);

        DirectX::XMFLOAT3 transformed{};

        DirectX::XMStoreFloat3(
            &transformed,
            worldPosition);

        worldMinimum.x =
            (std::min)(
                worldMinimum.x,
                transformed.x);

        worldMinimum.y =
            (std::min)(
                worldMinimum.y,
                transformed.y);

        worldMinimum.z =
            (std::min)(
                worldMinimum.z,
                transformed.z);

        worldMaximum.x =
            (std::max)(
                worldMaximum.x,
                transformed.x);

        worldMaximum.y =
            (std::max)(
                worldMaximum.y,
                transformed.y);

        worldMaximum.z =
            (std::max)(
                worldMaximum.z,
                transformed.z);
    }

    return AxisAlignedBoundingBox
    {
        worldMinimum,
        worldMaximum
    };
}

OrientedBoundingBox
ModelObject::GetOrientedBounds() const
{
    OrientedBoundingBox bounds;

    if (!m_model.IsInitialized())
    {
        return bounds;
    }

    const AxisAlignedBoundingBox&
        localBounds =
        m_model.GetLocalBounds();

    const DirectX::XMMATRIX world =
        m_transform.GetWorldMatrix();

    if (!Collision::CalculateOrientedBounds(
        localBounds,
        world,
        bounds))
    {
        return OrientedBoundingBox{};
    }

    return bounds;
}