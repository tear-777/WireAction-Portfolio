#include "../../Engine/Graphics/CombatPresentation.h"
#include "Enemy.h"

#include <algorithm>
#include <cmath>
#include "../Objects/TrainingManModel.h"
#include <Windows.h>
#include "../../Engine/Graphics/LightingShader.h"
#include "../../Engine/Core/Logger.h"

Enemy::Enemy(
    PhysicsWorld& physicsWorld,
    const DirectX::XMFLOAT3& initialPosition,
    const DirectX::XMFLOAT3& halfExtents)
    : m_physicsWorld(&physicsWorld),
    m_initialPosition(initialPosition)
{
    // 大きさに負の値が入らないようにする
    m_halfExtents.x =
        (std::max)(
            std::abs(halfExtents.x),
            0.01f);

    m_halfExtents.y =
        (std::max)(
            std::abs(halfExtents.y),
            0.01f);

    m_halfExtents.z =
        (std::max)(
            std::abs(halfExtents.z),
            0.01f);
}

bool Enemy::Initialize()
{
    if (m_physicsWorld == nullptr)
    {
        return false;
    }

    m_transform.SetPosition(
        m_initialPosition.x,
        m_initialPosition.y,
        m_initialPosition.z);

    if (!LoadTrainingManModel(m_visual,true)) return false;
    const auto& bounds=m_visual.GetLocalBounds();
    const float height=bounds.maximum.y-bounds.minimum.y;
    if(height<=.001f) {LOG_ERROR("Training model has invalid height");return false;}
    const float scale=2*m_halfExtents.y/height;
    using namespace DirectX;
    // Normalize around its feet, preserve proportions, face the city (-Z).
    const auto local=XMMatrixTranslation(-(bounds.minimum.x+bounds.maximum.x)*.5f,
        -bounds.minimum.y,-(bounds.minimum.z+bounds.maximum.z)*.5f)*
        XMMatrixScaling(scale,scale,scale);
    XMStoreFloat4x4(&m_modelLocal,local);
    for(auto& pose:m_partPoses)pose=std::make_shared<CombatPartPose>();
    UpdatePartPoses();
    SetEnabled(true);
    if(!ApplyAnimationPose()){Shutdown();return false;}

    return
        m_colliderId !=
        InvalidColliderId;
}

void Enemy::Update(
    float deltaSeconds)
{
    // 現時点では固有の行動処理はない
    (void)deltaSeconds;

    // Transformが外部で変更された場合にも
    // Colliderを現在位置へ合わせる
    SynchronizeCollider();
}

void Enemy::Draw(
    const Camera& camera)
{
    if (m_colliderId != InvalidColliderId)
    {
        const auto& p = GetPosition();
        LightingShader::SetDirectionalLight({.5f,-1,.5f},{1,1,1,1},{.3f,.3f,.35f,1});
        m_visual.Draw(DirectX::XMLoadFloat4x4(&m_modelLocal)*
            DirectX::XMMatrixTranslation(p.x,p.y-m_halfExtents.y,p.z),camera);
    }
    // The existing combat collider remains independent from the visual mesh.
}

void Enemy::Shutdown()
{
    for(auto& pose:m_partPoses)if(pose)pose->valid=false;
    m_visual.Shutdown();
    if (m_physicsWorld != nullptr &&
        m_colliderId !=
        InvalidColliderId)
    {
        m_physicsWorld->RemoveCollider(
            m_colliderId);
    }

    m_colliderId =
        InvalidColliderId;
}

void Enemy::SetPosition(
    float x,
    float y,
    float z)
{
    m_transform.SetPosition(
        x,
        y,
        z);

    // SetPosition直後からRaycast結果へ反映させる
    SynchronizeCollider();
}

const DirectX::XMFLOAT3&
Enemy::GetPosition() const
{
    return
        m_transform.GetPosition();
}

AxisAlignedBoundingBox
Enemy::GetWorldBounds() const
{
    const DirectX::XMFLOAT3& position =
        m_transform.GetPosition();

    return AxisAlignedBoundingBox
    {
        DirectX::XMFLOAT3(
            position.x -
                m_halfExtents.x,

            position.y -
                m_halfExtents.y,

            position.z -
                m_halfExtents.z),

        DirectX::XMFLOAT3(
            position.x +
                m_halfExtents.x,

            position.y +
                m_halfExtents.y,

            position.z +
                m_halfExtents.z)
    };
}

ColliderId Enemy::GetColliderId() const
{
    return m_colliderId;
}

bool Enemy::SynchronizeCollider()
{
    if (m_physicsWorld == nullptr ||
        m_colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    return
        m_physicsWorld->UpdateBox(
            m_colliderId,
            GetWorldBounds());
}

void Enemy::SetEnabled(bool enabled)
{
    if (enabled && IsDefeated()) return;
    if (enabled && m_colliderId == InvalidColliderId)
        m_colliderId = m_physicsWorld->AddBox(GetWorldBounds(),
            ToCollisionMask(CollisionLayer::Enemy) | ToCollisionMask(CollisionLayer::World));
    else if (!enabled && m_colliderId != InvalidColliderId)
    {
        m_physicsWorld->RemoveCollider(m_colliderId);
        m_colliderId = InvalidColliderId;
    }
}

float Enemy::ApplyDamage(float damage)
{
    if (m_colliderId == InvalidColliderId) return 0;
    const float applied = m_health.ApplyDamage(damage);
    if (IsDefeated()) SetEnabled(false);
    return applied;
}

void Enemy::Respawn()
{
    SetEnabled(false);
    m_health.Reset();
    RestartAnimation();
    SetPosition(m_initialPosition.x, m_initialPosition.y, m_initialPosition.z);
    SetEnabled(true);
}

// Static T-pose landmarks, in units of the fitted model height. +Z is the back.
// These are gameplay sockets, not additional World colliders.
CombatTargetPart Enemy::GetTargetPart(unsigned part) const
{
    if (part >= PartCount) return {};
    static const DirectX::XMFLOAT3 locations[] = {
        {0,.85f,.06f}, {.32f,.78f,0}, {-.32f,.78f,0},
        {.05f,.25f,.025f}, {-.05f,.25f,.025f}};
    static const DirectX::XMFLOAT3 normals[] = {
        {0,0,1}, {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,1}};
    const float h=2*m_halfExtents.y;
    const auto p=locations[part];
    return {m_colliderId,part,{p.x*h,(p.y-.5f)*h,p.z*h},
        (part==0 ? .045f : .06f)*h+3.5f, normals[part], part==0 ? 1.5f : .35f, m_partPoses[part]};
}
const char* Enemy::GetPartName(unsigned part)
{
    static const char* names[]={"うなじ","左腕","右腕","左脚","右脚"};
    return part<PartCount ? names[part] : "なし";
}

void Enemy::UpdatePartPoses()
{
    static const char* bones[]={"mixamorig:Neck","mixamorig:LeftForeArm","mixamorig:RightForeArm",
        "mixamorig:LeftLeg","mixamorig:RightLeg"};
    using namespace DirectX;
    const auto local=XMLoadFloat4x4(&m_modelLocal);
    const auto inverse=XMMatrixInverse(nullptr,local);
    for(unsigned i=0;i<PartCount;++i)
    {
        if(!m_partPoses[i])continue;
        auto& pose=*m_partPoses[i];
        const auto target=GetTargetPart(i);
        // Gameplay offsets use body-center origin; imported vertices use model coordinates.
        XMFLOAT3 point={target.localOffset.x,target.localOffset.y+m_halfExtents.y,target.localOffset.z};
        XMStoreFloat3(&point,XMVector3TransformCoord(XMLoadFloat3(&point),inverse));
        XMFLOAT3 animated,normal;
        pose.valid=m_visual.GetAnimatedSocket(bones[i],point,target.surfaceNormal,animated,normal);
        if(pose.valid)
        {
            XMStoreFloat3(&pose.localOffset,XMVector3TransformCoord(XMLoadFloat3(&animated),local));
            pose.localOffset.y-=m_halfExtents.y;
            XMStoreFloat3(&pose.surfaceNormal,XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&normal),local)));
        }
    }
}
bool Enemy::ApplyAnimationPose()
{
    if(!m_visual.SetAnimationPose(m_animationTime,0,true,!m_animationEnabled))return false;
    UpdatePartPoses();return true;
}
void Enemy::AdvanceAnimation(float seconds)
{
    if(!m_animationEnabled || !m_animationPlaying || IsDefeated() || m_colliderId==InvalidColliderId ||
        !std::isfinite(seconds) || seconds<=0)return;
    const double duration=GetAnimationDuration();
    if(duration<=0)return;
    m_animationTime=std::fmod(m_animationTime+seconds*m_animationSpeed,duration);
    if(!ApplyAnimationPose()){LOG_ERROR("Animation pose update failed");m_animationPlaying=false;}
}
void Enemy::SetAnimationEnabled(bool enabled)
{
    m_animationEnabled=enabled;
    if(!ApplyAnimationPose())m_animationPlaying=false;
}
void Enemy::SetAnimationSpeed(float speed)
{
    if(std::isfinite(speed))m_animationSpeed=std::clamp(speed,.1f,2.f);
}
void Enemy::RestartAnimation()
{
    m_animationTime=0;
    if(!ApplyAnimationPose())m_animationPlaying=false;
}

void Enemy::DrawLockOutline(CombatPresentation& presentation,const Camera& camera) const
{
    if(m_colliderId==InvalidColliderId)return;
    const auto& p=GetPosition();
    presentation.DrawOutline(m_visual,DirectX::XMLoadFloat4x4(&m_modelLocal)*
        DirectX::XMMatrixTranslation(p.x,p.y-m_halfExtents.y,p.z),camera);
}
