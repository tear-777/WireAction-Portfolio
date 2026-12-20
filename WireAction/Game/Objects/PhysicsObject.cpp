#include "PhysicsObject.h"
#include "TrainingManModel.h"
#include "../../Engine/Scene/RenderInterpolation.h"

#include <limits>
#include <algorithm>
#include <utility>

#include "../../Engine/Graphics/LightingShader.h"
#include "../../Engine/Physics/Collision.h"

PhysicsObject::PhysicsObject(
    std::wstring modelPath,
    std::wstring texturePath,
    const DirectX::XMFLOAT3& initialPosition)
    : m_modelPath(
        std::move(modelPath)),
    m_texturePath(
        std::move(texturePath)),
    m_initialPosition(
        initialPosition)
{
}

PhysicsObject::PhysicsObject(const DirectX::XMFLOAT3& playerSpawn, PlayerVisualProfile profile)
    : m_initialPosition(playerSpawn), m_usePlayerModel(true), m_profile(std::move(profile))
{
}

bool PhysicsObject::Initialize()
{
    m_transform.SetPosition(
        m_initialPosition.x,
        m_initialPosition.y,
        m_initialPosition.z);

    m_transform.SetRotation(
        0.0f,
        0.0f,
        0.0f);

    m_transform.SetScale(
        1.0f,
        1.0f,
        1.0f);

    m_rigidbody.SetMass(
        1.0f);

    m_rigidbody.SetVelocity(
        0.0f,
        0.0f,
        0.0f);

    m_rigidbody.SetGravity(
        0.0f,
        -9.81f,
        0.0f);

    m_rigidbody.SetUseGravity(
        true);

    m_rigidbody.SetKinematic(
        false);

    m_rigidbody.SetGrounded(
        false);

    using namespace DirectX;
    if (!m_usePlayerModel) {
        if (!m_model.Initialize(m_modelPath.c_str(), m_texturePath.c_str())) return false;
        m_bodyBounds = m_model.GetLocalBounds();
        XMStoreFloat4x4(&m_modelLocal, XMMatrixIdentity());
        return true;
    }

    // Keep the original player's local collision box, including its foot-level origin.
    m_bodyBounds = {{-.1f, 0.f, -.1f}, {.1f, 1.2f, .1f}};
    if (!LoadActorModel(m_model, m_profile.asset.c_str(), true)) return false;
    const auto& mesh = m_model.GetLocalBounds();
    const float height = mesh.maximum.y - mesh.minimum.y;
    if (height <= .001f) return false;
    const float scale = (m_bodyBounds.maximum.y - m_bodyBounds.minimum.y) / height;
    const auto feet = XMMatrixTranslation(
        -.5f * (mesh.minimum.x + mesh.maximum.x), -mesh.minimum.y,
        -.5f * (mesh.minimum.z + mesh.maximum.z));
    XMStoreFloat4x4(&m_modelLocal, feet * XMMatrixScaling(scale,scale,scale) *
        XMMatrixRotationY(XMConvertToRadians(m_profile.facingYawDegrees)));
    m_animation.Bind(m_profile.joints, height, m_profile.plantedFeet, &m_profile.staging);
    return true;
}

void PhysicsObject::Update(
    float)
{
    // 描画フレーム依存の処理は今後ここへ追加
}

void PhysicsObject::FixedUpdate(
    float fixedDeltaSeconds)
{
    m_rigidbody.Integrate(
        m_transform,
        fixedDeltaSeconds);
}

void PhysicsObject::PrepareRender(float alpha)
{
    const auto& p = GetPosition();
    m_renderPosition = m_hasRenderHistory ? InterpolateRenderPosition(m_previousRenderPosition,p,alpha) : p;
    m_renderPrepared = true;
}

AxisAlignedBoundingBox PhysicsObject::GetRenderBounds() const
{
    auto box = GetWorldBounds();
    const auto& p = GetPosition();
    const DirectX::XMFLOAT3 offset{m_renderPosition.x-p.x,m_renderPosition.y-p.y,m_renderPosition.z-p.z};
    box.minimum = {box.minimum.x+offset.x,box.minimum.y+offset.y,box.minimum.z+offset.z};
    box.maximum = {box.maximum.x+offset.x,box.maximum.y+offset.y,box.maximum.z+offset.z};
    return box;
}

DirectX::XMFLOAT3 PhysicsObject::GetRenderWaist() const
{
    using namespace DirectX;
    const float y = m_bodyBounds.minimum.y + .53f * (m_bodyBounds.maximum.y - m_bodyBounds.minimum.y);
    XMFLOAT3 waist;
    XMStoreFloat3(&waist,XMVector3TransformCoord(XMVectorSet(0,y,0,1),GetRenderBodyWorld()));
    return waist;
}

bool PhysicsObject::TryGetRenderWireNozzles(std::array<DirectX::XMFLOAT3, 2>& nozzles) const
{
    using namespace DirectX;
    const auto& bindPoints = m_profile.wireNozzleBindPoints;
    const auto& belt = m_profile.staging.bones[PlayerVisualProfile::StagingRig::Belt];
    if (!bindPoints || belt.empty() || !m_model.IsInitialized()) return false;

    const auto world = GetRenderModelWorld();
    std::array<XMFLOAT3, 2> exits;
    for (size_t i = 0; i < exits.size(); ++i) {
        XMFLOAT3 point, normal;
        if (!m_model.GetAnimatedSocket(belt.c_str(), (*bindPoints)[i], {0,1,0}, point, normal))
            return false;
        const auto position = XMVector3TransformCoord(XMLoadFloat3(&point), world);
        if (XMVector3IsNaN(position) || XMVector3IsInfinite(position)) return false;
        XMStoreFloat3(&exits[i], position);
    }
    nozzles = exits;
    return true;
}

void PhysicsObject::Draw(
    const Camera& camera)
{
    if (!m_model.IsInitialized())
    {
        return;
    }

    LightingShader::SetDirectionalLight(m_lightDirection, m_lightColor, m_ambientColor);

    m_model.Draw(GetRenderModelWorld(), camera);
}

DirectX::XMMATRIX PhysicsObject::GetRenderModelWorld() const
{
    return DirectX::XMLoadFloat4x4(&m_modelLocal) * GetRenderBodyWorld();
}

DirectX::XMMATRIX PhysicsObject::GetRenderBodyWorld() const
{
    Transform renderTransform = m_transform;
    if (m_renderPrepared)
        renderTransform.SetPosition(m_renderPosition.x,m_renderPosition.y,m_renderPosition.z);
    // Wire ends and gas follow the same visual waist as the mesh. Physics retains its own origin.
    const float height = m_bodyBounds.maximum.y - m_bodyBounds.minimum.y;
    const float lead = m_animation.HipLead();
    const float recast = m_animation.RecastLead();
    const float fallCatch = m_animation.FallCatchLead();
    // A little lift makes the belt's forward pull legible even from directly behind.
    const float lift = height * (.025f * lead + .065f * recast + .065f * fallCatch);
    const float forward = height * (.065f * lead + .070f * recast + .045f * fallCatch);
    return DirectX::XMMatrixTranslation(0.f, lift, forward) * renderTransform.GetWorldMatrix();
}

void PhysicsObject::Shutdown()
{
    m_rigidbody.ClearForces();
    m_model.Shutdown();
}

const DirectX::XMFLOAT3&
PhysicsObject::GetPosition() const
{
    return m_transform.GetPosition();
}

void PhysicsObject::SetPosition(
    float x,
    float y,
    float z)
{
    m_transform.SetPosition(
        x,
        y,
        z);
}

Rigidbody&
PhysicsObject::GetRigidbody()
{
    return m_rigidbody;
}

const Rigidbody&
PhysicsObject::GetRigidbody() const
{
    return m_rigidbody;
}

AxisAlignedBoundingBox
PhysicsObject::GetWorldBounds() const
{
    if (!m_model.IsInitialized())
    {
        return AxisAlignedBoundingBox{};
    }

    const AxisAlignedBoundingBox&
        localBounds = m_bodyBounds;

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
        const DirectX::XMVECTOR localPosition =
            DirectX::XMLoadFloat3(
                &corner);

        const DirectX::XMVECTOR worldPosition =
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
PhysicsObject::GetOrientedBounds() const
{
    OrientedBoundingBox bounds;

    if (!m_model.IsInitialized())
    {
        return bounds;
    }

    if (!Collision::CalculateOrientedBounds(
        m_bodyBounds,
        m_transform.GetWorldMatrix(),
        bounds))
    {
        return OrientedBoundingBox{};
    }

    return bounds;
}
