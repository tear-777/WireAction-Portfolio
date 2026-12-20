#include "CombatController.h"
#include "../../Engine/Physics/Rigidbody.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;
namespace
{
    float Length(FXMVECTOR v) { return XMVectorGetX(XMVector3Length(v)); }
    bool Reachable(const PhysicsWorld& world, const XMFLOAT3& player, const XMFLOAT3& anchor, ColliderId enemy)
    {
        const auto delta = XMVectorSubtract(XMLoadFloat3(&anchor), XMLoadFloat3(&player));
        const float distance = Length(delta);
        if (distance > CombatController::MaximumRange || distance < .01f) return false;
        XMFLOAT3 direction;
        XMStoreFloat3(&direction, XMVectorScale(delta, 1 / distance));
        PhysicsRaycastHit hit;
        return !world.Raycast({player, direction}, distance, hit, enemy,
            ToCollisionMask(CollisionLayer::World));
    }
}

bool CombatTargetPart::Resolve(const PhysicsWorld& world, XMFLOAT3& position) const
{
    if(pose && !pose->valid)return false;
    const auto& offset=pose ? pose->localOffset : localOffset;
    XMFLOAT3 center;
    XMFLOAT4 orientation;
    if (!world.GetColliderCenter(enemy, center) || !world.GetColliderOrientation(enemy, orientation)) return false;
    XMStoreFloat3(&position, XMVectorAdd(XMLoadFloat3(&center),
        XMVector3Rotate(XMLoadFloat3(&offset), XMLoadFloat4(&orientation))));
    return true;
}

bool CombatTargetPart::ResolveNormal(const PhysicsWorld& world,XMFLOAT3& normal) const
{
    XMFLOAT4 orientation;
    if((pose && !pose->valid) || !world.GetColliderOrientation(enemy,orientation))return false;
    const auto& local=pose ? pose->surfaceNormal : surfaceNormal;
    XMStoreFloat3(&normal,XMVector3Rotate(XMLoadFloat3(&local),XMLoadFloat4(&orientation)));
    return true;
}

bool CombatController::Lock(const CombatTargetPart& target, const PhysicsWorld& world)
{
    XMFLOAT3 p;
    if (!target.Resolve(world, p)) return false;
    if (IsLocked() && m_selected.enemy!=target.enemy) Detach();
    m_selected = target;
    if (!IsAttached() && !IsPositioning() && !IsActionActive()) m_action = CombatAction::LockOn;
    return true;
}

void CombatController::Reset()
{
    Detach();
    m_attackDebug={};
    m_action = CombatAction::LockOn;
    m_selected = {};
    m_horizontal = m_vertical = 0;
    m_distanceInput = 0.0f;
    m_hitCount = 0;
    m_hitFlash = 0;
    m_lastResult = CombatAttackResult::None;
    m_lastHit = {};
}

void CombatController::Detach()
{
    if (m_action == CombatAction::AttackApproach)
    {
        m_lastResult = CombatAttackResult::Interrupted;
        m_attackDebug.end=AttackDebugEnd::Cancelled;
    }
    m_attackReturnRequested = false;
    m_returnOrbitRadius = m_returnDistanceOffset = 0;
    m_action = CombatAction::LockOn; // Explicit cancellation must also end Exit (e.g. ground contact).
    m_attackPart = {};
    m_attackStep = false;
    ClearWire();
    m_attackClosing = false;
}

void CombatController::ClearWire()
{
    m_orbitSocket={};
    m_environmentPositioning = m_positioningRequested = false;
    m_distanceOffset = 0.0f;
    m_beginOrbit = false;
    m_attached = {};
    m_hasPreviousAnchor = false;
    m_length = 0;
}

bool CombatController::Attach(const PhysicsWorld& world, const XMFLOAT3& player, bool environment)
{
    if (IsActionActive()) return false;
    XMFLOAT3 anchor;
    if (!m_selected.Resolve(world, anchor)) return false;
    if (environment)
    {
        if (!world.GetColliderCenter(m_selected.enemy, anchor)) return false;
        if (m_enemyOrbitWire && !Reachable(world,player,anchor,m_selected.enemy)) return false;
    }
    else if (!Reachable(world, player, anchor, m_selected.enemy)) return false;
    m_environmentPositioning = environment;
    m_positioningRequested = environment;
    m_attached = environment ? CombatTargetPart{} : m_selected;
    // A stable torso socket, independent of the selected attack part.
    m_orbitSocket={};
    if(environment) m_orbitSocket.enemy=m_selected.enemy;
    m_distanceOffset = 0.0f;
    AxisAlignedBoundingBox bounds{};
    m_minimumOrbitDistance = 12.0f;
    if (world.GetAxisAlignedBox(m_selected.enemy,bounds))
    {
        const float dx=(std::max)(std::abs(bounds.minimum.x-anchor.x),std::abs(bounds.maximum.x-anchor.x));
        const float dz=(std::max)(std::abs(bounds.minimum.z-anchor.z),std::abs(bounds.maximum.z-anchor.z));
        m_minimumOrbitDistance=(std::max)(12.0f,std::hypot(dx,dz)+6.0f);
    }
    m_length = std::clamp(environment ? std::hypot(player.x-anchor.x,player.z-anchor.z) :
        Length(XMVectorSubtract(XMLoadFloat3(&player), XMLoadFloat3(&anchor))),
        m_minimumOrbitDistance+2.0f,(std::max)(45.0f,m_minimumOrbitDistance+2.0f));
    m_previousAnchor = anchor;
    m_hasPreviousAnchor = true;
    m_beginOrbit = true;
    m_orbitHeightOffset = environment ? (std::max)(0.0f, player.y-anchor.y) : 0.0f;
    m_action = CombatAction::Orbit;
    return true;
}

void CombatController::SetDistanceInput(float value)
{
    m_distanceInput = std::clamp(value, -1.0f, 1.0f);
}

bool CombatController::GetPositioningDirection(const PhysicsWorld& world, const XMFLOAT3& player,
    const XMFLOAT3& velocity, XMFLOAT3& direction) const
{
    XMFLOAT3 center;
    if (!IsLocked() || !world.GetColliderCenter(m_selected.enemy, center)) return false;
    auto radial = XMVectorSet(player.x-center.x,0,player.z-center.z,0);
    if (Length(radial)<.001f) radial=XMVectorSet(0,0,-1,0);
    radial=XMVector3Normalize(radial);
    auto tangent=XMVector3Cross(radial,XMVectorSet(0,1,0,0));
    float sign=m_orbitSign;
    if (!IsPositioning()) sign=XMVectorGetX(XMVector3Dot(tangent,XMLoadFloat3(&velocity)))<0 ? -1.f : 1.f;
    if (std::abs(m_horizontal)>.1f) sign=m_horizontal>0 ? 1.f : -1.f;
    XMStoreFloat3(&direction,XMVector3Normalize(XMVectorAdd(XMVectorScale(tangent,sign),
        XMVectorScale(radial,m_distanceInput))));
    return true;
}

void CombatController::Validate(const PhysicsWorld& world, const XMFLOAT3& player)
{
    XMFLOAT3 p;
    if (IsLocked() && (!m_selected.Resolve(world, p) ||
        Length(XMVectorSubtract(XMLoadFloat3(&player), XMLoadFloat3(&p))) > MaximumRange + 15))
    {
        // A defeated target must not cancel the inertial exit following the lethal hit.
        if (m_action == CombatAction::Exit) { ClearWire(); m_attackPart = {}; }
        else
        {
            const bool attacking=m_action==CombatAction::AttackApproach;
            Detach();
            if(attacking)m_attackDebug.end=AttackDebugEnd::TargetLost;
        }
        m_selected = {};
    }
    if (m_action == CombatAction::AttackApproach && !m_attackPart.Resolve(world, p))
    { Detach(); m_attackDebug.end=AttackDebugEnd::TargetLost; }
    if (IsAttached() && m_action != CombatAction::AttackApproach &&
        (!m_attached.Resolve(world, p) || !Reachable(world, player, p, m_attached.enemy))) Detach();
    if (IsPositioning() && m_enemyOrbitWire &&
        (!m_orbitSocket.Resolve(world,p) || !Reachable(world,player,p,m_orbitSocket.enemy))) Detach();
}

void CombatController::SetInput(float horizontal, float vertical)
{
    m_horizontal = std::clamp(horizontal, -1.0f, 1.0f);
    m_vertical = std::clamp(vertical, -1.0f, 1.0f);
}

bool CombatController::StartAttackApproach(const PhysicsWorld& world, const XMFLOAT3& player,
    Rigidbody& body, bool blocked)
{
    if (IsActionActive()) return false; // Repeated F must not erase the active attack record.
    Validate(world, player);
    m_attackDebug={};
    m_attackDebug.part=m_selected.part;
    if (!IsLocked() || blocked)
    { m_attackDebug.end=blocked ? AttackDebugEnd::Blocked : AttackDebugEnd::NoLock; return false; }
    XMFLOAT3 target;
    AxisAlignedBoundingBox bounds;
    if (!m_selected.Resolve(world, target) || !world.GetAxisAlignedBox(m_selected.enemy, bounds) ||
        !Reachable(world, player, target, m_selected.enemy))
    { m_attackDebug.end=AttackDebugEnd::Unreachable; return false; }
    m_returnOrbitRadius = IsPositioning() ? m_length : 0.f;
    m_returnDistanceOffset = IsPositioning() ? m_distanceOffset : 0.f;
    // 攻撃入力は通常旋回を前提にしない。未接続なら選択部位へ戦闘ワイヤーを自動射出する。
    if (!IsAttached() && !Attach(world, player)) return false;
    m_beginOrbit = false;
    auto forward = XMVectorSetY(XMVectorSubtract(XMLoadFloat3(&target), XMLoadFloat3(&player)), 0);
    if (Length(forward) < .1f) forward = XMVectorSetY(XMLoadFloat3(&body.GetVelocity()), 0);
    if (Length(forward) < .1f) forward = XMVectorSet(0,0,1,0);
    forward = XMVector3Normalize(forward);
    // 攻撃部位の真上にあるCollider外側を通過点にする。従来の大きな横迂回は
    // 通常旋回との区別を曖昧にし、大型の敵では刃の届かない距離になっていた。
    // 横方向は入力による弱い操舵だけに任せ、基本経路は正面への攻撃接近にする。
    m_passOffset = {0.0f, (std::max)(bounds.maximum.y + 2.5f - target.y, 0.0f), 0.0f};
    XMStoreFloat3(&m_passForward, forward);
    m_attackPart = m_selected; // Freeze identity, while resolving the moving part every step.
    m_attackPreviousTarget = target;
    m_action = CombatAction::AttackApproach;
    m_attackClosing = false;
    m_attackDebug.end=AttackDebugEnd::Approaching;
    m_actionTime = 0;
    m_attackStep = false;
    m_lastResult = CombatAttackResult::None;
    // Attack owns movement immediately: stop orbit drift before it can carry
    // the player out of range while the approach tries to turn back.
    XMFLOAT3 entryPoint;
    GetRushPoint(world,entryPoint);
    auto entryDirection = XMVectorSubtract(XMLoadFloat3(&entryPoint),XMLoadFloat3(&player));
    if (Length(entryDirection)<.001f) entryDirection=forward;
    const float entrySpeed=std::clamp(Length(XMLoadFloat3(&body.GetVelocity())),25.f,45.f);
    XMFLOAT3 entryVelocity;
    XMStoreFloat3(&entryVelocity,XMVectorScale(XMVector3Normalize(entryDirection),entrySpeed));
    body.SetVelocity(entryVelocity);
    // 地上からでも攻撃接近を開始できる。攻撃速度に離陸の最低上向き速度を補う。
    if (body.IsGrounded())
    {
        auto velocity = body.GetVelocity();
        velocity.y = (std::max)(velocity.y, 8.0f);
        body.SetVelocity(velocity);
        body.SetGrounded(false);
    }
    return true;
}

bool CombatController::GetRushPoint(const PhysicsWorld& world, XMFLOAT3& point) const
{
    if (m_action != CombatAction::AttackApproach || !m_attackPart.Resolve(world, point)) return false;
    XMFLOAT3 normal;
    if(m_attackPart.ResolveNormal(world,normal) && Length(XMLoadFloat3(&normal))>.1f)
    {
        AxisAlignedBoundingBox bounds;
        if(!world.GetAxisAlignedBox(m_attackPart.enemy,bounds)) return false;
        // Exit the expanded body box along the animated surface normal.
        const float p[]={point.x,point.y,point.z};
        const float n[]={normal.x,normal.y,normal.z};
        const float low[]={bounds.minimum.x-1.5f,bounds.minimum.y-1.5f,bounds.minimum.z-1.5f};
        const float high[]={bounds.maximum.x+1.5f,bounds.maximum.y+1.5f,bounds.maximum.z+1.5f};
        bool inside=true;float exit=1e9f;
        for(int axis=0;axis<3;++axis)
        {
            inside=inside && p[axis]>=low[axis] && p[axis]<=high[axis];
            if(n[axis]>.001f) exit=(std::min)(exit,(high[axis]-p[axis])/n[axis]);
            if(n[axis]<-.001f) exit=(std::min)(exit,(low[axis]-p[axis])/n[axis]);
        }
        const float normalLength=Length(XMLoadFloat3(&normal));
        const float distance=m_attackClosing ?
            (std::max)(0.f,m_attackPart.hitRadius*m_hitRadiusScale)*.65f/normalLength :
            (inside ? (std::max)(1.5f,exit) : 1.5f);
        point.x+=normal.x*distance;point.y+=normal.y*distance;point.z+=normal.z*distance;
        return true;
    }
    point.x += m_passOffset.x;
    point.y += m_passOffset.y;
    point.z += m_passOffset.z;
    return true;
}

void CombatController::BeginExit(CombatAttackResult result)
{
    ClearWire(); // No orbit tension may pull the player back after the strike.
    m_action = CombatAction::Exit;
    m_actionTime = 0;
    m_attackStep = false;
    m_lastResult = result;
}

void CombatController::UpdateAttackApproach(const PhysicsWorld& world, const XMFLOAT3& player, Rigidbody& body, float dt)
{
    XMFLOAT3 point;
    if (!GetRushPoint(world, point)) { Detach(); m_attackDebug.end=AttackDebugEnd::TargetLost; return; }
    auto desired = XMVectorSubtract(XMLoadFloat3(&point), XMLoadFloat3(&player));
    const float speed = Length(XMLoadFloat3(&body.GetVelocity()));
    // The outside point is a staging waypoint, not the end of the attack.
    // Start the final approach before a fast step can overshoot that waypoint.
    if(!m_attackClosing && Length(desired)<(std::max)(3.f,speed*dt*2.f)) {
        m_attackClosing=true;
        if(!GetRushPoint(world,point)){Detach();m_attackDebug.end=AttackDebugEnd::TargetLost;return;}
        desired=XMVectorSubtract(XMLoadFloat3(&point),XMLoadFloat3(&player));
    }
    if (Length(desired) < .1f) desired = XMLoadFloat3(&m_passForward);
    desired = XMVector3Normalize(desired);
    // Held orbit input does not bend the committed attack away from its target.
    auto direction = speed > .01f ? XMVectorScale(XMLoadFloat3(&body.GetVelocity()), 1 / speed) : desired;
    const float dot = std::clamp(XMVectorGetX(XMVector3Dot(direction, desired)), -1.f, 1.f);
    auto turn = XMVectorSubtract(desired, XMVectorScale(direction, dot));
    if (Length(turn) < .001f && dot < 0)
    {
        turn = XMVector3Cross(direction, XMVectorSet(0,1,0,0));
        if (Length(turn) < .001f) turn = XMVector3Cross(direction, XMVectorSet(1,0,0,0));
    }
    if (Length(turn) > .001f)
    {
        const float angle = (std::min)(std::acos(dot), XMConvertToRadians(120) * dt);
        direction = XMVectorAdd(XMVectorScale(direction, std::cos(angle)),
            XMVectorScale(XMVector3Normalize(turn), std::sin(angle)));
    }
    const float extraSpeed = (std::min)(40.f * dt, (std::max)(0.f, 45.f - speed));
    XMFLOAT3 velocity;
    XMStoreFloat3(&velocity, XMVectorScale(direction, speed + extraSpeed));
    body.SetVelocity(velocity);
    m_attackStep = true;
    m_attackStepSeconds = dt;
}

float CombatController::CalculateDamage(float relativeSpeed)
{
    if (!std::isfinite(relativeSpeed)) return 0;
    return 10.f + 1.4f * std::clamp(relativeSpeed, 0.f, 50.f);
}

CombatHit CombatController::PostPhysics(const PhysicsWorld& world, const XMFLOAT3& previousPlayer,
    const XMFLOAT3& player, bool grounded, bool hitWall)
{
    if (!IsActionActive()) return {};
    if (grounded || hitWall)
    {
        const bool attacking=m_action==CombatAction::AttackApproach;
        Detach();
        if(attacking)m_attackDebug.end=grounded ? AttackDebugEnd::Ground : AttackDebugEnd::Wall;
        return {};
    }
    if (m_action != CombatAction::AttackApproach || !m_attackStep) return {};
    m_attackStep = false;
    XMFLOAT3 target;
    if (!m_attackPart.Resolve(world, target)) { Detach(); m_attackDebug.end=AttackDebugEnd::TargetLost; return {}; }
    // Sweep in the moving part's relative space, after world collision resolution.
    const auto start = XMVectorSubtract(XMLoadFloat3(&previousPlayer), XMLoadFloat3(&m_attackPreviousTarget));
    const auto end = XMVectorSubtract(XMLoadFloat3(&player), XMLoadFloat3(&target));
    const auto segment = XMVectorSubtract(end, start);
    const float squared = XMVectorGetX(XMVector3LengthSq(segment));
    const float t = squared > .000001f ? std::clamp(-XMVectorGetX(XMVector3Dot(start, segment)) / squared, 0.f, 1.f) : 0.f;
    const float distance = Length(XMVectorAdd(start, XMVectorScale(segment, t)));
    XMFLOAT3 strikePosition, targetPosition;
    XMStoreFloat3(&strikePosition, XMVectorLerp(XMLoadFloat3(&previousPlayer), XMLoadFloat3(&player), t));
    XMStoreFloat3(&targetPosition, XMVectorLerp(XMLoadFloat3(&m_attackPreviousTarget), XMLoadFloat3(&target), t));
    m_attackPreviousTarget = target;
    // Sweep only the committed part, including its configured blade reach.
    // Nape and limb hits must arrive from the exposed side of the chosen socket.
    XMFLOAT3 surface{};
    m_attackPart.ResolveNormal(world,surface);
    const auto normal=XMLoadFloat3(&surface);
    const bool exposed=Length(normal)<.1f || XMVectorGetX(XMVector3Dot(
        XMVectorSubtract(XMLoadFloat3(&strikePosition),XMLoadFloat3(&targetPosition)),normal))>=0;
    const float radius=m_attackPart.hitRadius*m_hitRadiusScale;
    const bool visible=distance < .01f || Reachable(world,strikePosition,targetPosition,m_attackPart.enemy);
    const bool hit=exposed && distance<=radius && visible;
    const float relativeSpeed=Length(segment)/(std::max)(m_attackStepSeconds,.000001f);
    const float damage=(m_damageBase+m_damageSpeedFactor*std::clamp(relativeSpeed,0.f,m_damageSpeedCap))*m_attackPart.damageScale;
    // Keep the closest tested pass for misses, and the actual accepted sample
    // for hits. Later exit frames cannot replace this diagnostic snapshot.
    if(hit || !m_attackDebug.hasSample || distance<m_attackDebug.distance)
    {
        m_attackDebug.hasSample=true;
        m_attackDebug.speed=relativeSpeed;
        m_attackDebug.angle=Length(normal)>.1f && squared>.000001f ? XMConvertToDegrees(std::acos(std::clamp(
            XMVectorGetX(XMVector3Dot(XMVectorNegate(XMVector3Normalize(segment)),XMVector3Normalize(normal))),-1.f,1.f))) : -1.f;
        m_attackDebug.distance=distance;m_attackDebug.radius=radius;
        m_attackDebug.exposed=exposed;m_attackDebug.visible=visible;m_attackDebug.inRange=distance<=radius;
        m_attackDebug.partMultiplier=m_attackPart.damageScale;m_attackDebug.estimatedDamage=damage;
    }
    if (hit)
    {
        ++m_hitCount;
        m_hitFlash = .35f;
        m_lastHit = {m_attackPart.enemy, m_attackPart.part, relativeSpeed, damage};
        m_attackDebug.end=AttackDebugEnd::Hit;
        BeginExit(CombatAttackResult::Hit);
        return m_lastHit;
    }
    // Passing the staging waypoint must not turn an unlanded strike into Exit.
    const auto beyondPart=XMVectorSubtract(XMLoadFloat3(&player),XMLoadFloat3(&target));
    if (m_attackClosing && XMVectorGetX(XMVector3Dot(beyondPart, XMLoadFloat3(&m_passForward))) >
        (std::max)(2.f,m_attackPart.hitRadius*m_hitRadiusScale))
    {
        m_attackDebug.end=AttackDebugEnd::Passed;
        BeginExit(CombatAttackResult::Miss);
    }
    return {};
}

void CombatController::FixedUpdate(const PhysicsWorld& world, const XMFLOAT3& player,
    Rigidbody& body, float dt, bool blocked)
{
    if (dt <= 0) return;
    m_hitFlash = (std::max)(0.f, m_hitFlash - dt);
    Validate(world, player);
    if (IsActionActive())
    {
        if (body.IsGrounded() || blocked)
        {
            const bool attacking=m_action==CombatAction::AttackApproach;
            Detach();
            if(attacking)m_attackDebug.end=blocked ? AttackDebugEnd::Blocked : AttackDebugEnd::Ground;
            return;
        }
        m_actionTime += dt;
        if (m_action == CombatAction::Exit)
        {
            if (m_actionTime >= m_exitDuration)
            {
                m_action = CombatAction::LockOn;
                // The living selected target and held input are required. Attach
                // only changes orbit state; bounded steering handles the turn.
                if (m_attackReturnRequested && IsLocked() && Attach(world,player,true))
                {
                    if (m_returnOrbitRadius > 0)
                    {
                        m_length = (std::max)(m_returnOrbitRadius,m_minimumOrbitDistance+2.f);
                        m_distanceOffset = m_returnDistanceOffset;
                        m_beginOrbit = false; // Keep the pre-attack orbit sign.
                    }
                    m_attackPart = {};
                }
            }
        }
        else if (m_actionTime >= 2.5f) { m_attackDebug.end=AttackDebugEnd::Timeout; BeginExit(CombatAttackResult::Miss); }
        else UpdateAttackApproach(world, player, body, dt);
        return;
    }
    XMFLOAT3 anchor;
    if (IsPositioning())
    {
        // Orbit is driven by input intent; terrain tether rendering is independent.
        if (!m_positioningRequested || !world.GetColliderCenter(m_selected.enemy,anchor)) return;
    }
    else if (!GetAnchor(world, anchor)) return;
    const auto anchorVector = XMLoadFloat3(&anchor);
    auto anchorVelocity = XMVectorZero();
    if (m_hasPreviousAnchor) anchorVelocity = XMVectorScale(XMVectorSubtract(anchorVector, XMLoadFloat3(&m_previousAnchor)), 1 / dt);
    m_previousAnchor = anchor;
    m_hasPreviousAnchor = true;
    if (blocked) return;
    if (m_beginOrbit)
    {
        m_beginOrbit = false;
        const auto offset = XMVectorSubtract(XMLoadFloat3(&player), anchorVector);
        const auto tangent = XMVector3Cross(offset, XMVectorSet(0,1,0,0));
        m_orbitSign = XMVectorGetX(XMVector3Dot(tangent, XMLoadFloat3(&body.GetVelocity()))) < 0 ? -1.f : 1.f;
        if (body.IsGrounded() && (!IsPositioning() || m_vertical >= -.1f))
        {
            auto launch = body.GetVelocity();
            launch.y = (std::max)(launch.y, 10.f);
            body.SetVelocity(launch);
            body.SetGrounded(false);
        }
    }
    if (IsPositioning() && body.IsGrounded() && m_vertical >= -.1f)
    {
        m_orbitHeightOffset=(std::max)(m_orbitHeightOffset,player.y+4.f-anchor.y);
        auto launch=body.GetVelocity();
        launch.y=(std::max)(launch.y,10.f);
        body.SetVelocity(launch);
        body.SetGrounded(false);
    }
    if (!OwnsMovement(body.IsGrounded(), blocked)) return;

    auto radial = XMVectorSubtract(XMLoadFloat3(&player), anchorVector);
    if (IsPositioning()) radial=XMVectorSetY(radial,0);
    const float distance = Length(radial);
    if (distance < .01f) return;
    radial = XMVectorScale(radial, 1 / distance);
    auto relative = XMVectorSubtract(XMLoadFloat3(&body.GetVelocity()), anchorVelocity);
    const float speed = Length(relative);
    auto tangent = XMVector3Cross(radial, XMVectorSet(0, 1, 0, 0));
    if (Length(tangent) < .01f) tangent = XMVectorSet(1, 0, 0, 0);
    tangent = XMVector3Normalize(tangent);
    if (std::abs(m_horizontal) > .1f) m_orbitSign = m_horizontal > 0 ? 1.f : -1.f;
    auto desired = XMVectorScale(tangent, m_orbitSign);
    // Build useful tangential speed even when the launch's vertical velocity
    // already exceeds the old total-speed threshold. Never clamp fast entries.
    const float horizontalSpeed = std::hypot(XMVectorGetX(relative), XMVectorGetZ(relative));
    const float minimumRadius = (std::max)(18.0f,m_minimumOrbitDistance+2.0f);
    const float maximumRadius = (std::max)(IsPositioning() ? m_positioningMaximumDistance : 45.0f,minimumRadius);
    const float speedRatio = std::clamp((horizontalSpeed-18.0f)/32.0f,0.0f,1.0f);
    const float baseRadius = std::clamp(minimumRadius+(45.0f-minimumRadius)*speedRatio,minimumRadius,maximumRadius);
    // Clamp the accumulated input to the current usable range. Holding E at
    // the limit must not create a delay before Q starts bringing us back.
    if (IsPositioning()) m_distanceOffset=std::clamp(m_distanceOffset+m_distanceInput*m_positioningDistanceSpeed*dt,
        minimumRadius-baseRadius,maximumRadius-baseRadius);
    const float desiredRadius = std::clamp(baseRadius+
        (IsPositioning() ? m_distanceOffset : 0.f), minimumRadius,maximumRadius);
    m_length += std::clamp(desiredRadius-m_length,-6.0f*dt,10.0f*dt);
    if (horizontalSpeed < 18.0f)
    {
        const float along = XMVectorGetX(XMVector3Dot(relative, desired));
        const float available = -along + std::sqrt((std::max)(0.0f,
            along*along + 18.0f*18.0f-horizontalSpeed*horizontalSpeed));
        relative = XMVectorAdd(relative, XMVectorScale(desired, (std::min)(28.0f*dt, available)));
    }
    const float steeringSpeed = Length(relative);
    const float verticalBeforeTurn = XMVectorGetY(relative);
    const float inputMagnitude = std::abs(m_horizontal) > .1f ? 1.f : .5f;
    if (inputMagnitude > .001f)
    {
        desired = XMVector3Normalize(desired);
        if (steeringSpeed < .001f) {}
        else
        {
            // Bounded steering preserves incoming speed, including speeds above boost limits.
            const auto direction = XMVectorScale(relative, 1 / steeringSpeed);
            const float dot = std::clamp(XMVectorGetX(XMVector3Dot(direction, desired)), -1.0f, 1.0f);
            auto turn = XMVectorSubtract(desired, XMVectorScale(direction, dot));
            if (Length(turn) < .001f && dot < 0)
                turn = XMVector3Cross(direction, radial);
            if (Length(turn) > .001f)
            {
                const float angle = (std::min)(std::acos(dot),
                    XMConvertToRadians(std::abs(m_horizontal) > .1f ?
                        m_manualOrbitTurnDegrees : m_orbitTurnDegrees) * dt);
                relative = XMVectorScale(XMVectorAdd(XMVectorScale(direction, std::cos(angle)),
                    XMVectorScale(XMVector3Normalize(turn), std::sin(angle))), steeringSpeed);
            }
        }
    }
    // Horizontal orbit steering must not erase the vertical input each step.
    if (std::abs(m_vertical) > .1f)
    {
        const float turnedHorizontal = std::hypot(XMVectorGetX(relative),XMVectorGetZ(relative));
        const float originalHorizontal = std::sqrt((std::max)(0.0f,
            steeringSpeed*steeringSpeed-verticalBeforeTurn*verticalBeforeTurn));
        if (turnedHorizontal > .001f)
            relative = XMVectorScale(relative,originalHorizontal/turnedHorizontal);
        relative = XMVectorSetY(relative, verticalBeforeTurn);
    }
    // Slack rope exerts no pull. Taut rope adds bounded radial tension, never position teleportation.
    const float radialSpeed = XMVectorGetX(XMVector3Dot(relative, radial));
    const float tangentSpeedSq = (std::max)(0.0f, Length(relative) * Length(relative) - radialSpeed * radialSpeed);
    const float stretch = distance - m_length;
    if (stretch > -.25f)
    {
        const float engagement = std::clamp((stretch + .25f) / .5f, 0.0f, 1.0f);
        const float tension = std::clamp(engagement * tangentSpeedSq / distance +
            (std::max)(0.0f, stretch) * 20 + (std::max)(0.0f, radialSpeed) * 6,
            0.0f, (std::max)(100.0f,tangentSpeedSq/(std::max)(distance,1.0f)+100.0f));
        relative = XMVectorSubtract(relative, XMVectorScale(radial, tension * dt));
    }
    // Recover toward the speed-dependent orbit radius, not only the enemy clearance.
    // Apply radial velocity assistance without changing tangential momentum.
    if (distance < m_length)
    {
        const float currentRadial = XMVectorGetX(XMVector3Dot(relative,radial));
        const float desiredRadial = std::clamp((m_length-distance)*2.0f,0.0f,12.0f);
        if (currentRadial < desiredRadial)
            relative = XMVectorAdd(relative,XMVectorScale(radial,
                (desiredRadial-currentRadial)*(1-std::exp(-12.0f*dt))));
    }
    // Above the outer target, remove outward drift without teleporting or
    // discarding tangential speed. A short recovery overshoot remains possible.
    if (distance > maximumRadius)
    {
        const float outward = XMVectorGetX(XMVector3Dot(relative,radial));
        const float inward = -(std::min)(12.0f,(distance-maximumRadius)*4.0f);
        if (outward > inward)
            relative=XMVectorAdd(relative,XMVectorScale(radial,(inward-outward)*(1-std::exp(-12.f*dt))));
    }
    // Flight assistance belongs only to attached orbit, never rush or free flight.
    m_orbitHeightOffset = std::clamp(m_orbitHeightOffset + m_vertical * 12.f * dt, -25.f, 25.f);
    const float desiredVerticalSpeed = std::clamp((anchor.y + m_orbitHeightOffset - player.y) * 1.8f +
        m_vertical * 8.f, -14.f, 16.f);
    const float vertical = XMVectorGetY(relative);
    const float gravityCompensation = body.IsUsingGravity() ? -body.GetGravity().y * dt : 0.f;
    const float verticalAcceleration = std::abs(m_vertical) > .1f ? 28.f : 12.f;
    relative = XMVectorSetY(relative, vertical + std::clamp(desiredVerticalSpeed - vertical,
        -verticalAcceleration*dt, verticalAcceleration*dt) + gravityCompensation);
    XMFLOAT3 result;
    XMStoreFloat3(&result, XMVectorAdd(relative, anchorVelocity));
    body.SetVelocity(result);
}
