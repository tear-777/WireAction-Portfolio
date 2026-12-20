#include "DualWireActionController.h"
#include "WireTurnClearance.h"

#include <algorithm>
#include <limits>
#include <cmath>
#include <DirectXMath.h>

#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/Collision.h"
#include "../../Engine/Physics/Rigidbody.h"
#include "../../Engine/Scene/Transform.h"

WireLoadFrame DualWireActionController::SampleLoadFrame()
{
    const bool normalArc = HasNormalTraversalArc();
    const bool swingLoaded = HasLoadedSwing();
    const auto groundLaunch = GetGroundLaunchPreparation();
    WirePullSource source = WirePullSource::Other;
    PillarOrbitFrame orbit;
    if (IsBridgeSwing()) source = WirePullSource::Bridge;
    else if (IsPillarOrbit()) {
        source = WirePullSource::PillarOrbit;
        orbit.poseDirection = OrbitPoseDirection();
        orbit.turnRate = PillarTurnRate();
        DirectX::XMFLOAT3 anchor{};
        if (TryGetInputOrbitSupport(anchor)) orbit.inputSupport = anchor;
    }
    else if (IsNormalAirShot()) source = WirePullSource::NormalAir;
    const bool swing = source == WirePullSource::Bridge || source == WirePullSource::PillarOrbit;
    const bool loaded = swing ? swingLoaded : (normalArc || IsPullingPlayer());
    const auto shot = m_wirePull.Sample(source, loaded);
    // The swing camera sees rope load; a pending ground launch still owns the player's pose.
    const bool pulling = swing ? shot.IsLoaded() && !groundLaunch.IsActive() : loaded;
    return {IsAnyAttached(), pulling, normalArc, shot, groundLaunch,
        swingLoaded, CanFrameSwingAscent(), orbit};
}

GroundLaunchPreparation DualWireActionController::GetGroundLaunchPreparation() const
{
    if (!IsSwingLaunchWaiting()) return {};
    const float step = (std::max)(0.f, m_launchDelayRemainingTime - m_groundPlantHoldTime);
    using Phase = GroundLaunchPreparation::Phase;
    return {step > 0.f ? Phase::LastStep : Phase::Braced, step};
}

void DualWireActionController::UpdateAltitudeSupport(
    const PhysicsWorld& world, const DirectX::XMFLOAT3& position, float dt)
{
    if (dt <= 0.0f) return;
    auto smooth = [](float value) { const float t = std::clamp(value, 0.0f, 1.0f); return t*t*(3-2*t); };
    float anchorHeight = -10000.0f, roofHeight = -10000.0f;
    for (const auto* wire : {&m_leftWire, &m_rightWire})
    {
        if (!wire->IsAttached()) continue;
        anchorHeight = (std::max)(anchorHeight, wire->GetAnchorPoint().y);
        AxisAlignedBoundingBox box{};
        if (world.GetAxisAlignedBox(wire->GetAnchorColliderId(), box))
            roofHeight = (std::max)(roofHeight, box.maximum.y);
    }
    // Use the connected building first. Otherwise use the nearest local footprint,
    // so a remote tower cannot raise the reference height of the whole city.
    if (roofHeight == -10000.0f)
    {
        std::vector<ColliderId> nearby;
        world.OverlapAabb({{position.x-30,-10000,position.z-30},
            {position.x+30,10000,position.z+30}}, nearby, InvalidColliderId,
            ToCollisionMask(CollisionLayer::WireAnchor));
        float nearest = 30.0f*30.0f;
        for (auto id : nearby)
        {
            AxisAlignedBoundingBox box{};
            if (!world.GetAxisAlignedBox(id,box)) continue;
            const float dx = position.x-std::clamp(position.x,box.minimum.x,box.maximum.x);
            const float dz = position.z-std::clamp(position.z,box.minimum.z,box.maximum.z);
            const float distance = dx*dx+dz*dz;
            if (distance < nearest) { nearest=distance; roofHeight=box.maximum.y; }
        }
    }
    const float lift = anchorHeight == -10000.0f ? 1.0f :
        1.0f-smooth((position.y-anchorHeight-2.0f)/10.0f);
    const float roof = roofHeight == -10000.0f ? 0.0f : smooth((position.y-roofHeight-8.0f)/8.0f);
    const float blend = 1.0f-std::exp(-dt/0.35f);
    m_supportLiftScale += (lift-m_supportLiftScale)*blend;
    m_roofDescentWeight += (roof-m_roofDescentWeight)*blend;
}

// Turn existing flight speed through the bottom of the arc once per descending shot.
bool DualWireActionController::UpdateDiveRecovery(Rigidbody& body, const DirectX::XMFLOAT3& position,
    float dt, const PhysicsWorld& world, float feetOffset, ColliderId ignored)
{
    const auto v = body.GetVelocity();
    const float horizontal = std::hypot(v.x, v.z);
    const bool shallowRise = m_neutralFlightPitch && !UsesSwingArc();
    if (!m_diveCaught && v.y < 0) {
        const float lookAhead = .35f;
        const float reach = (shallowRise ? 3.f : 2.f) - v.y * lookAhead;
        for (float ahead : {0.f, lookAhead}) {
            const DirectX::XMFLOAT3 origin{position.x + v.x*ahead, position.y-feetOffset+.05f,
                position.z+v.z*ahead};
            PhysicsRaycastHit hit{};
            if (world.Raycast({origin,{0,-1,0}},reach,hit,ignored,ToCollisionMask(CollisionLayer::World)) &&
                hit.collision.normal.y > .6f) {
                m_diveCaught = true;
                m_diveTurnRemaining = shallowRise ? .55f : .45f;
                break;
            }
        }
    }
    if (m_diveTurnRemaining <= 0) return false;
    const float step = (std::min)(dt,m_diveTurnRemaining);
    m_diveTurnRemaining -= step;
    const float speed = std::hypot(horizontal,v.y);
    const float pitch = std::atan2(v.y,horizontal);
    const float target = shallowRise ? std::atan2((std::min)(10.f,speed*.40f),horizontal)
        : std::atan2((std::min)(8.f,speed*.32f),horizontal);
    if (pitch >= target) { m_diveTurnRemaining=0; return false; }
    const float angle = (std::min)(target,pitch+DirectX::XMConvertToRadians(145.f)*step);
    const float scale = speed*std::cos(angle)/horizontal;
    body.SetVelocity(v.x*scale,speed*std::sin(angle),v.z*scale);
    return true;
}

float DualWireActionController::HighDiveWeight(float descent) const
{
    if(!m_highDiveEnabled)return 0.f;
    const float t=std::clamp((descent-m_highDiveStart)/(std::max)(1.f,m_highDiveRange),0.f,1.f);
    return t*t*(3.f-2.f*t);
}

namespace
{
constexpr float NormalArcCooldown = 1.f;
constexpr float LevelArcDuration = .4f;

// Hand over to the existing dive arc as downward speed builds.
float LevelClimbWeight(float descent)
{
    return std::clamp((12.f - descent) / 9.f, 0.f, 1.f);
}
}

// Only a new, deliberate uphill shot can renew the arc during ascent.
bool DualWireActionController::UpdateNormalArc(Rigidbody& body, const DirectX::XMFLOAT3& p,
    float dt, bool blocked, const PhysicsWorld* world, float feet, ColliderId ignored)
{
    if (dt <= 0.f) return false;
    const bool flow=UsesContinuousTraversal();
    const auto v=body.GetVelocity();
    const bool attached=IsAnyAttached();
    const auto left=m_leftWire.GetAttachmentRevision(), right=m_rightWire.GetAttachmentRevision();
    const bool fresh=attached && (!m_normalArcAttached || left!=m_normalArcLeft || right!=m_normalArcRight);
    if(fresh || body.IsGrounded() || blocked)m_highDiveCredit=0.f;
    m_normalArcAttached=attached; m_normalArcLeft=left; m_normalArcRight=right;
    m_normalArcCooldown=(std::max)(0.f,m_normalArcCooldown-dt);
    m_normalArcPeak=(std::max)(m_normalArcPeak,p.y);
    if (body.IsGrounded() || (v.y < -2.f && p.y < m_normalArcPeak-2.f && m_normalArcCooldown<=0.f)) {
        m_normalArcUsed=false; m_normalArcPeak=p.y;
    }
    const bool excluded=!m_normalArcEnabled || m_normalArcStrength<=0.f || blocked ||
        !attached || UsesSwingArc() || m_combatVisualMode || !body.IsUsingGravity() ||
        body.IsGrounded() || m_descentRequested || m_extending ||
        m_launchPending || m_launchReady || IsSwingLaunchWaiting();
    const bool newClimb = m_climbShotPending && flow && m_ascentRequested && m_climbShot > 0.f;
    m_climbShotPending = false;
    if(excluded) {
        m_climbShot = 0.f;
        m_normalArcAge=m_normalArcPending=-1.f;
        return false;
    }
    if(newClimb || (fresh && !m_normalArcUsed && m_normalArcAge<0.f && (!flow || v.y<=2.f))) {
        m_normalArcAge=-1.f;
        m_normalArcPending=0.f;m_flowDescent=(std::max)(0.f,-v.y);
    }
    const float planar=std::hypot(v.x,v.z), speed=std::hypot(planar,v.y);
    DirectX::XMFLOAT3 support{},anchor{};
    if(!TryGetPhysicalAnchorCenter(support) || !TryGetVirtualAnchor(anchor)) {
        m_normalArcAge=m_normalArcPending=-1.f;return false;
    }
    if(planar<6.f) {
        // Allow the existing launch/low-speed assist to build speed without
        // requiring another shot. An already-started arc is not renewed.
        m_normalArcAge=-1.f;
        if(m_normalArcPending>=0.f) {
            m_normalArcPending+=dt;
            if(m_normalArcPending>1.2f)m_normalArcPending=-1.f;
        }
        return false;
    }
    // Do not visibly pull upward from a ground anchor, or reverse a player's heading.
    const float forward=(support.x-p.x)*v.x/planar+(support.z-p.z)*v.z/planar;
    if(support.y<p.y+1.f || forward < (flow?-(std::max)(4.f,planar*.25f):-4.f)) {
        m_normalArcAge=-1.f;
        if(m_normalArcPending>=0.f) {
            m_normalArcPending+=dt;
            if(m_normalArcPending>1.2f)m_normalArcPending=-1.f;
        }
        return false;
    }
    if(m_normalArcPending>=0.f) {
        m_normalArcPending+=dt;
        if(flow)m_flowDescent=(std::max)(m_flowDescent,(std::max)(0.f,-v.y));
        const float distance=std::sqrt((anchor.x-p.x)*(anchor.x-p.x)+
            (anchor.y-p.y)*(anchor.y-p.y)+(anchor.z-p.z)*(anchor.z-p.z));
        bool nearFloor=false;
        if(world) {
            PhysicsRaycastHit hit{};
            nearFloor=world->Raycast({{p.x,p.y-feet+.05f,p.z},{0,-1,0}},
                m_normalArcLowHeight+(std::max)(0.f,-v.y)*.2f,hit,ignored,
                ToCollisionMask(CollisionLayer::World)) && hit.collision.normal.y>.6f;
        }
        // Soft tension threshold accommodates the existing elastic virtual rope.
        const float radial=((p.x-anchor.x)*v.x+(p.y-anchor.y)*v.y+(p.z-anchor.z)*v.z)/(std::max)(distance,.001f);
        const float predicted=distance+(std::max)(0.f,radial)*.2f;
        if((flow || m_pullDelayRemainingTime<=0.f) && (nearFloor ||
            (m_normalArcPending>=(flow?.02f:.12f) &&
             (flow?predicted:distance)>=GetVirtualWireLength()*(flow?.7f:.8f)))) {
            m_normalArcPending=-1.f;m_normalArcAge=0.f;m_normalArcUsed=true;
            m_normalArcCooldown=NormalArcCooldown;m_normalArcPeak=p.y;
            m_flowDuration=std::clamp(LevelArcDuration+std::atan2(m_flowDescent,planar)/DirectX::XM_PIDIV2*.9f,LevelArcDuration,1.1f);
        } else if(m_normalArcPending>1.2f) m_normalArcPending=-1.f;
    }
    if(m_normalArcAge<0.f)return false;
    const float duration=flow?m_flowDuration:(std::max)(.15f,m_normalArcDuration);
    const float step=(std::min)(dt,duration-m_normalArcAge);
    if(step<=0.f) {m_normalArcAge=-1.f;return false;}
    const float phase=(m_normalArcAge+step*.5f)/duration;
    const float envelope=flow?.25f+.75f*std::sin(DirectX::XM_PI*phase):std::sin(DirectX::XM_PI*phase);
    m_normalArcAge+=step;
    const float diveRatio=flow?std::clamp((m_flowDescent-12.f)/28.f,0.f,1.f):0.f;
    const float diveGain=diveRatio*diveRatio*(3.f-2.f*diveRatio)*m_flowDiveGain;
    const float highDive=flow?HighDiveWeight(m_flowDescent):0.f;
    const float basePitch=flow?std::clamp(m_flowLevelPitch+m_flowDescent*.4f+4.f*diveGain,m_flowLevelPitch,32.f+4.f*diveGain):m_normalArcPitch;
    const float baseTarget=std::clamp(basePitch+
        (m_shotDeliberateClimb?5.f:0.f)+6.f*m_skillWeight+highDive*m_highDiveExtraPitch,
        5.f,35.f+4.f*diveGain+highDive*m_highDiveExtraPitch);
    // Rotate the existing velocity toward a bounded goal. Repeated shots
    // can restore the climb angle, but never add a stack of vertical impulses.
    const float climb = flow && m_ascentRequested && m_skillWeight <= 0.f
        ? m_climbShot * LevelClimbWeight(m_flowDescent) : 0.f;
    const float target=DirectX::XMConvertToRadians(baseTarget + climb * (std::max)(0.f,34.f-baseTarget));
    const float pitch=std::atan2(v.y,planar);
    // Limit altitude gain at high speed, without reducing the total speed.
    const float baseRise=(flow?std::clamp(8.f+m_flowDescent*.32f+4.f*diveGain,8.f,m_flowRiseLimit+4.f*diveGain):12.f)+3.f*m_skillWeight+highDive*m_highDiveExtraRise;
    const float riseCap=baseRise + climb * (std::max)(0.f,18.f-baseRise);
    const float cap=std::asin(std::clamp(riseCap/(std::max)(speed,riseCap),0.f,1.f));
    const float goal=(std::min)(target,cap);
    const float angle=pitch+(std::min)((std::max)(0.f,goal-pitch),
        DirectX::XMConvertToRadians(150.f)*m_normalArcStrength*(1.f+m_skillWeight)*envelope*step);
    const float nextPlanar=speed*std::cos(angle);
    const DirectX::XMFLOAT3 next{v.x*nextPlanar/planar,speed*std::sin(angle),v.z*nextPlanar/planar};
    if(world) {
        PhysicsSweepHit hit{};
        if(world->SweepAabb({{p.x-.5f,p.y-feet,p.z-.5f},{p.x+.5f,p.y+feet,p.z+.5f}},
            {next.x*.12f,next.y*.12f,next.z*.12f},hit,ignored,ToCollisionMask(CollisionLayer::World)) &&
            hit.collision.normal.y<.6f) {
            m_normalArcAge=-1.f;
            m_skillPending=m_skillRemaining=m_skillWeight=0.f;
            return false;
        }
    }
    // Transfer ownership only after the safety sweep succeeds. Clear the
    // interrupted recovery's latch too, so an aborted arc can recover again.
    if(m_lowRecoveryRemaining>0.f)m_relaunchLatched=false;
    m_lowRecoveryRemaining=0.f;m_diveTurnRemaining=0.f;
    if(next.y>v.y)BeginSkillTurn();
    if(next.y>0.f && next.y>v.y)m_highDiveCredit=(std::max)(m_highDiveCredit,highDive);
    body.SetVelocity(next);
    // Existing air control shares this budget; extra descent gravity fades while turning.
    m_upwardPullAcceleration+=(std::max)(0.f,next.y-v.y)/dt;
    if(m_normalArcAge>=duration)m_normalArcAge=-1.f;
    return true;
}

void DualWireActionController::UpdateGroundRelaunch(Rigidbody& body,
    const DirectX::XMFLOAT3& position, float dt, bool blocked,
    const PhysicsWorld* world, float feetOffset, ColliderId ignoredCollider)
{
    if (dt <= 0) return;
    m_swingJump.Update(dt, position.y, body.GetVelocity().y, body.IsGrounded(),
        !blocked && (!UsesSwingArc() || IsBridgeSwing()) && (HasNormalTraversalArc() || IsPullingPlayer()));
    UpdateSkillTurn(body,position,dt,blocked);
    if (UpdateNormalArc(body,position,dt,blocked,world,feetOffset,ignoredCollider)) return;
    const bool descendingShot = IsSwingPrototype() && IsAnyAttached() && m_diveShot;
    DirectX::XMFLOAT3 support{};
    const auto velocity = body.GetVelocity();
    const bool canTurn = descendingShot && !body.IsGrounded() &&
        std::hypot(velocity.x, velocity.z) >= 4.f && TryGetPhysicalAnchorCenter(support) &&
        support.y >= position.y + 1.f && m_lowRecoveryRemaining <= 0.f && !m_relaunchLatched;
    if (!canTurn || blocked || m_descentRequested) m_diveTurnRemaining = 0.f;
    if (IsSwingPrototype() && m_swingGroundLaunch && (m_launchPending || m_launchReady)) {
        ResetGroundRelaunch();
        return;
    }
    if (blocked || m_descentRequested || !IsAnyAttached() ||
        std::hypot(body.GetVelocity().x, body.GetVelocity().z) < 3.0f)
    {
        // A cancelled/failed pulse must not permanently disable the grounded
        // fallback if it never gained enough height to clear the normal latch.
        if (m_lowRecoveryRemaining > 0.0f) m_relaunchLatched = false;
        m_lowRecoveryRemaining = 0.0f;
    }
    if (m_relaunchLatched && m_lowRecoveryRemaining <= 0.0f)
    {
        m_relaunchClearTime = !body.IsGrounded() && position.y > m_relaunchHeight + 1.0f ?
            m_relaunchClearTime + dt : 0.0f;
        if (m_relaunchClearTime >= 0.15f) m_relaunchLatched = false;
    }
    if (canTurn && !blocked && !m_descentRequested && world &&
        UpdateDiveRecovery(body,position,dt,*world,feetOffset,ignoredCollider)) return;
    if (world && !canTurn && (descendingShot || !UsesSwingArc()) && !blocked && !m_descentRequested && IsAnyAttached() &&
        std::hypot(velocity.x, velocity.z) >= 3.0f)
    {
        if (!m_relaunchLatched && !body.IsGrounded() && velocity.y <= 0.0f && body.IsUsingGravity())
        {
            // Look down at both the feet and the near-future footprint. Only
            // walkable ground counts; walls/enemies cannot trigger a launch.
            const float lookAhead = std::clamp(m_lowRecoveryLookAhead, 0.0f, 0.35f);
            const float approachHeight = m_lowRecoveryHeight +
                (m_neutralFlightPitch && !UsesSwingArc() ? 1.f : 0.f);
            const float reach = (std::min)(6.0f, approachHeight +
                (std::max)(0.0f, -velocity.y) * lookAhead);
            for (float ahead : {0.0f, lookAhead})
            {
                PhysicsRaycastHit hit{};
                const DirectX::XMFLOAT3 origin{position.x + velocity.x * ahead,
                    position.y - feetOffset + 0.05f, position.z + velocity.z * ahead};
                if (world->Raycast({origin, {0,-1,0}}, reach + 0.05f, hit,
                    ignoredCollider, ToCollisionMask(CollisionLayer::World)) && hit.collision.normal.y > 0.6f)
                {
                    m_lowRecoveryRemaining = 0.35f;
                    m_relaunchLatched = true;
                    m_relaunchHeight = position.y;
                    m_relaunchClearTime = 0.0f;
                    m_highAnchorPending = true;
                    break;
                }
            }
        }
        if (m_lowRecoveryRemaining > 0.0f)
        {
            // A finite acceleration pulse, not a permanent altitude hold or a
            // repeated impulse. Existing forward speed remains untouched.
            const float step = (std::min)(dt, m_lowRecoveryRemaining);
            const float targetSpeed = m_lowRecoverySpeed +
                (m_neutralFlightPitch && !UsesSwingArc() ? .5f : 0.f);
            const float gain = (std::min)((std::max)(0.0f, targetSpeed - velocity.y), 80.0f * step);
            body.SetVelocity(velocity.x, velocity.y + gain, velocity.z);
            if (velocity.y + gain > 0.0f) body.SetGrounded(false);
            m_upwardPullAcceleration += gain / dt;
            m_lowRecoveryRemaining = (std::max)(0.0f, m_lowRecoveryRemaining - dt);
            if (m_lowRecoveryRemaining <= 0.0f && velocity.y + gain <= 0.0f)
                m_relaunchLatched = false;
            m_groundContactTime = m_groundConnectionGap = 0.0f;
            return;
        }
    }
    if (blocked || m_descentRequested || !body.IsGrounded() || m_relaunchLatched ||
        std::hypot(velocity.x,velocity.z) < 3.0f)
    { m_groundContactTime = m_groundConnectionGap = 0; return; }
    if (!IsAnyAttached())
    {
        m_groundConnectionGap += dt;
        if (m_groundConnectionGap > .4f) m_groundContactTime = 0;
        return; // Preserve progress across the 0.3 s reconnect, but never launch detached.
    }
    m_groundConnectionGap = 0;
    m_groundContactTime += dt;
    if (m_groundContactTime + 0.00001f < 0.25f) return;
    body.SetVelocity(velocity.x,(std::max)(velocity.y,m_groundRelaunchSpeed),velocity.z);
    body.SetGrounded(false);
    m_relaunchHeight = position.y;
    m_relaunchLatched = true;
    m_highAnchorPending = true;
    m_relaunchClearTime = m_groundContactTime = 0;
    // Ground escape is a modest velocity floor, not a renewed full climb budget.
}

// Clip the forward path against the deck footprint expanded by the player's body.
bool DualWireActionController::PlanBridgePass(const PhysicsWorld& world,ColliderId ignored,
    const AxisAlignedBoundingBox& deck,const DirectX::XMFLOAT3& p,
    const DirectX::XMFLOAT3& heading,BridgePass& pass) const
{
    float entry=-1e6f, exit=1e6f;
    auto clip=[&](float origin,float dir,float low,float high) {
        if (std::abs(dir)<.0001f) return origin>=low && origin<=high;
        float a=(low-origin)/dir,b=(high-origin)/dir;
        if(a>b) std::swap(a,b);
        entry=(std::max)(entry,a); exit=(std::min)(exit,b);
        return entry<exit;
    };
    if (!clip(p.x,heading.x,deck.minimum.x-m_bridgeBodyHigh.x,deck.maximum.x-m_bridgeBodyLow.x) ||
        !clip(p.z,heading.z,deck.minimum.z-m_bridgeBodyHigh.z,deck.maximum.z-m_bridgeBodyLow.z) ||
        exit<=0.f) return false;
    const float ceiling=deck.minimum.y-m_bridgeBodyHigh.y-1.5f;
    entry=(std::max)(0.f,entry-1.f);
    const float drop=(std::max)(0.f,p.y-ceiling);
    if (drop>entry*.9f) return false;
    const DirectX::XMFLOAT3 gate{p.x+heading.x*entry,p.y-drop,p.z+heading.z*entry};
    auto blocked=[&](const DirectX::XMFLOAT3& from,const DirectX::XMFLOAT3& displacement) {
        AxisAlignedBoundingBox body{{from.x+m_bridgeBodyLow.x,from.y+m_bridgeBodyLow.y+.03f,from.z+m_bridgeBodyLow.z},
            {from.x+m_bridgeBodyHigh.x,from.y+m_bridgeBodyHigh.y,from.z+m_bridgeBodyHigh.z}};
        PhysicsSweepHit hit{};
        return world.SweepAabb(body,displacement,hit,ignored,ToCollisionMask(CollisionLayer::World));
    };
    if ((entry>.01f && blocked(p,{gate.x-p.x,-drop,gate.z-p.z})) ||
        blocked(gate,{heading.x*(exit-entry+1),0,heading.z*(exit-entry+1)})) return false;
    pass={p,heading,entry,exit+1,ceiling,true};
    pass.deck = deck;
    return true;
}

void DualWireActionController::GuideBridgeEntry(Rigidbody& body,const DirectX::XMFLOAT3& p,float dt)
{
    const auto& route=m_bridgePass;
    if (!route.active || dt<=0) return;
    const float travelled = route.Travel(p);
    if (travelled>=route.exit) { m_bridgePass.active=false; return; }
    const auto v=body.GetVelocity();
    const float horizontal=std::hypot(v.x,v.z);
    if (horizontal<1.f) return;
    // Aim slightly ahead of the lip so there is room to ease into the dive.
    const float remaining=(std::max)(horizontal*dt,route.entry-travelled-horizontal*.08f);
    const float slope=(route.ceiling-p.y)/remaining;
    if (p.y<=route.ceiling && v.y <= (route.ceiling-p.y)/dt) {
        // Below the beam, carry a steep upswing forward through the opening.
        // Relax the pitch limit continuously over the second half of the pass.
        if (travelled < route.entry || v.y <= 0.f) return;
        const float forwardSpeed = v.x * route.heading.x + v.z * route.heading.z;
        if (forwardSpeed <= 0.f) return;
        const float progress = (travelled - route.entry) / (route.exit - route.entry);
        const float fade = std::clamp(2.f * progress - 1.f, 0.f, 1.f);
        const float ease = fade * fade * (3.f - 2.f * fade);
        const float limit = DirectX::XMConvertToRadians(18.f + 72.f * ease);
        if (std::atan2(v.y, forwardSpeed) <= limit) return;
        const float arcSpeed = std::hypot(forwardSpeed, v.y);
        const float carry = arcSpeed * std::cos(limit) - forwardSpeed;
        body.SetVelocity(v.x + route.heading.x * carry, arcSpeed * std::sin(limit),
            v.z + route.heading.z * carry);
        return;
    }
    // Rotate the current speed into the approach line; the collision solver still owns position.
    const float desiredPitch=std::atan(std::clamp(slope,-1.25f,0.f));
    const float currentPitch=std::atan2(v.y,horizontal);
    const float blend=route.entry-travelled>horizontal*.12f ? -std::expm1(-dt/.055f) : 1.f;
    const float pitch=currentPitch+((std::min)(currentPitch,desiredPitch)-currentPitch)*blend;
    const float speed=std::hypot(horizontal,v.y);
    const float vy=(std::min)(v.y,speed*std::sin(pitch));
    const float planar=std::sqrt((std::max)(0.f,speed*speed-vy*vy));
    body.SetVelocity(route.heading.x*planar,vy,route.heading.z*planar);
}

// Input-selected turns use visible surfaces on the intended side.
static constexpr float DeepStickThreshold = .8f;

std::optional<float> DualWireActionController::AttachedTurnHeadingLimit(
    const DirectX::XMFLOAT3& position, float stickX) const
{
    // Brief corrections retain ordinary steering. Once a hold is underway,
    // keep its support just to the inside of the path until the orbit takes over.
    if (m_attachedTurnElapsed < .12f || m_attachedTurnStick * stickX <= 0.f ||
        std::abs(stickX) < DeepStickThreshold) return std::nullopt;
    const auto& wire = stickX > 0.f ? m_rightWire : m_leftWire;
    if (!wire.IsAttached()) return std::nullopt;
    const auto anchor = wire.GetAnchorPoint();
    const float bearing = std::atan2(anchor.x-position.x, anchor.z-position.z);
    return bearing - std::copysign(DirectX::XMConvertToRadians(16.f), stickX);
}

static bool CanEnterInputOrbit(const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& velocity,
    const DirectX::XMFLOAT3& anchor, float side)
{
    const float speed = std::hypot(velocity.x, velocity.z);
    if (speed < 4.f || anchor.y < position.y - 2.f) return false;
    const float dx = anchor.x - position.x, dz = anchor.z - position.z;
    const float radius = std::hypot(dx, dz);
    const float lateral = (dx * velocity.z - dz * velocity.x) / speed;
    const float along = (dx * velocity.x + dz * velocity.z) / speed;
    return radius >= (std::max)(8.f, speed * .35f) && lateral * side >= radius * .2f &&
        along >= -radius * .2f;
}

bool DualWireActionController::FindInputOrbitTargets(const PhysicsWorld& world, ColliderId ignored,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& heading,
    const DirectX::XMFLOAT3& velocity, PhysicsRaycastHit (&hits)[2])
{
    const float speed = std::hypot(velocity.x, velocity.z);
    const float side = m_turnInput > 0.f ? 1.f : -1.f;
    const DirectX::XMFLOAT3 right{heading.z,0,-heading.x};
    const float minimum = (std::max)(8.f,speed*.35f);
    float best = -1e9f;
    PhysicsRaycastHit selected{};
    // Only actual, unobstructed surface hits on the requested side are eligible.
    for (float angle : {25.f,40.f,55.f,70.f}) for (float slope : {.15f,.4f,.7f}) {
        const float a=DirectX::XMConvertToRadians(angle)*side;
        const DirectX::XMFLOAT3 direction{heading.x*std::cos(a)+right.x*std::sin(a),slope,
            heading.z*std::cos(a)+right.z*std::sin(a)};
        PhysicsRaycastHit hit{};
        if (!world.Raycast({position,direction},m_maximumWireDistance,hit,ignored) ||
            !(world.GetCollisionLayers(hit.colliderId)&ToCollisionMask(CollisionLayer::WireAnchor))) continue;
        const auto p=hit.collision.point;
        const float radius=std::hypot(p.x-position.x,p.z-position.z);
        if (radius<minimum || p.y<position.y-2.f) continue;
        if (m_padOrbitControls) {
            const auto& wire = side > 0 ? m_rightWire : m_leftWire;
            const auto anchor = wire.IsAttached() && wire.GetAnchorColliderId() == hit.colliderId
                ? wire.GetAnchorPoint() : p;
            if (!CanEnterInputOrbit(position, velocity, anchor, side)) continue;
        }
        const float score=-std::abs(radius-(std::max)(18.f,speed*.8f))-
            std::abs(angle-45.f)*.15f+(hit.colliderId==m_previewSupport?6.f:0.f);
        if (score>best) { best=score; selected=hit; }
    }
    if (selected.colliderId==InvalidColliderId) return false;
    hits[0]=hits[1]={};
    const int primary=side>0?1:0;
    hits[primary]=selected;
    // A second nearby surface hit is optional; never invent an endpoint in space.
    auto endpoint=selected.collision.point;
    endpoint.y+=.45f;
    const DirectX::XMFLOAT3 direction{endpoint.x-position.x,endpoint.y-position.y,endpoint.z-position.z};
    PhysicsRaycastHit adjacent{};
    if (world.Raycast({position,direction},m_maximumWireDistance,adjacent,ignored) &&
        adjacent.colliderId==selected.colliderId) {
        const auto a=adjacent.collision.point,b=selected.collision.point;
        const float separation=std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));
        if(separation>.1f && separation<1.f) hits[1-primary]=adjacent;
    }
    m_previewSupport=selected.colliderId;
    m_sharedPreview=m_pillarPreview=false;
    m_bridgePreview={};
    return true;
}

// Both preview and firing consume these same surface hits. Rays originate at
// the player, so an intervening solid cannot produce a marker behind it.
void DualWireActionController::FindTrialTargets(const PhysicsWorld& world, ColliderId ignored,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& forward, float viewPitch,
    float climb, PhysicsRaycastHit (&hits)[2])
{
    const DirectX::XMFLOAT3 right{forward.z, 0, -forward.x};
    auto probe = [&](float lateral, float slope, PhysicsRaycastHit& result) {
        const DirectX::XMFLOAT3 direction{forward.x + right.x*lateral, slope,
            forward.z + right.z*lateral};
        PhysicsRaycastHit hit{};
        if (!world.Raycast({position,direction},m_maximumWireDistance,hit,ignored) ||
            hit.collision.distance < 3.f ||
            !(world.GetCollisionLayers(hit.colliderId) & ToCollisionMask(CollisionLayer::WireAnchor)))
            return false;
        result = hit;
        return true;
    };
    const ColliderId previousSupport = m_previewSupport;
    m_previewSupport = InvalidColliderId;
    m_sharedPreview = false;
    m_pillarPreview = false;
    m_bridgePreview = {};
    // Aim at one surface ahead. Elevated probes acquire an overhead beam
    // without requiring the player to look straight up.
    const float slope = std::clamp(viewPitch, -1.5f, 1.5f);
    // A horizontal view through an opening misses the beam itself. Look for a
    // deck spanning the aimed route, then verify a real shot from the player.
    auto findOpening = [&](PhysicsRaycastHit& selected) {
        const float reach = m_maximumWireDistance;
        const float endX = position.x + forward.x*reach, endZ = position.z + forward.z*reach;
        AxisAlignedBoundingBox corridor{
            {(std::min)(position.x,endX)-1,position.y-reach,(std::min)(position.z,endZ)-1},
            {(std::max)(position.x,endX)+1,position.y+reach,(std::max)(position.z,endZ)+1}};
        std::vector<ColliderId> candidates;
        world.OverlapAabb(corridor,candidates,ignored,ToCollisionMask(CollisionLayer::WireAnchor));
        float best = reach;
        bool found = false;
        for (auto id : candidates) {
            AxisAlignedBoundingBox box{};
            if (!world.GetAxisAlignedBox(id,box)) continue;
            const float width=box.maximum.x-box.minimum.x, depth=box.maximum.z-box.minimum.z;
            const float thickness=box.maximum.y-box.minimum.y;
            if (box.minimum.y<=1 || thickness>=(std::max)(width,depth)*.4f) continue;
            const float middleY=(box.minimum.y+box.maximum.y)*.5f;
            RaycastHit lip{};
            if (!Collision::Raycast({{position.x,middleY,position.z},forward},box,reach,lip) ||
                lip.distance<2.f) continue;
            const float aimedHeight=position.y+slope*lip.distance;
            if (aimedHeight>box.maximum.y+1.f || aimedHeight<position.y-(std::max)(4.f,lip.distance*.45f)) continue;
            // Keep slight aim jitter on a valid beam, without pulling a route
            // beside the deck into its footprint.
            const float score=lip.distance-(id==previousSupport ? 2.f : 0.f);
            if (score>=best) continue;
            BridgePass route{};
            PhysicsRaycastHit surface{};
            if (!PlanBridgePass(world,ignored,box,position,forward,route) ||
                !probe(0,(middleY-position.y)/lip.distance,surface) || surface.colliderId!=id) continue;
            selected=surface;
            m_bridgePreview=route;
            best=score;
            found=true;
        }
        return found;
    };
    // An explicitly aimed pillar takes priority over an assisted bridge capture.
    for (int sample=0;sample<4;++sample) {
        const bool opening=sample==1;
        const float pitch=sample<2 ? slope : (sample==2 ? .5f : -.5f);
        PhysicsRaycastHit center{};
        if (opening) {
            if (!findOpening(center)) continue;
        } else if (!probe(0, pitch, center)) {
            if (previousSupport == InvalidColliderId) continue;
            if ((!probe(-.025f, pitch, center) || center.colliderId != previousSupport) &&
                (!probe(.025f, pitch, center) || center.colliderId != previousSupport)) continue;
        }
        if (!opening && pitch != slope && std::abs(center.collision.normal.y) < .5f) continue;
        // Prefer the upper part of a near-level wall hit. Verify the raised
        // point against the same collider before displaying or committing it.
        // Imported building strips must not appear as thin standalone pillars.
        // They remain valid anchors in the normal left/right probing below.
        if(world.GetCollisionLayers(center.colliderId)&ToCollisionMask(CollisionLayer::CompositeSurface))continue;
        AxisAlignedBoundingBox bounds{};
        const bool hasBounds = world.GetAxisAlignedBox(center.colliderId, bounds);
        if (hasBounds) {
            const float width = bounds.maximum.x-bounds.minimum.x;
            const float depth = bounds.maximum.z-bounds.minimum.z;
            const float height = bounds.maximum.y-bounds.minimum.y;
            const bool pillar = (std::min)(width,depth) <= 7.f;
            const bool beam = bounds.minimum.y > 1.f && height < (std::max)(width,depth)*.4f;
            if (!pillar && !beam) continue;
            if (beam && !opening && !PlanBridgePass(world,ignored,bounds,position,forward,m_bridgePreview)) continue;
            m_pillarPreview = pillar && (std::max)(width,depth)<=12.f && height>(std::max)(width,depth);
            if (m_pillarPreview) {
                m_previewCenter = {(bounds.minimum.x+bounds.maximum.x)*.5f,0,
                    (bounds.minimum.z+bounds.maximum.z)*.5f};
                m_previewClearance = .5f*std::hypot(width,depth)+1.25f;
            }
        }
        if (hasBounds && std::abs(center.collision.normal.y) < .5f && std::abs(viewPitch) < .12f) {
            const float height = bounds.maximum.y - bounds.minimum.y;
            const float margin = (std::min)(.5f, height*.5f);
            const float aimY = std::clamp(position.y + 12.f, bounds.minimum.y+margin,
                bounds.maximum.y-margin);
            const auto& point = center.collision.point;
            const float reach = std::hypot(point.x-position.x, point.z-position.z);
            PhysicsRaycastHit raised{};
            if (reach > .01f && probe(0, (aimY-position.y)/reach, raised) &&
                raised.colliderId == center.colliderId) center = raised;
        }
        m_sharedPreview = true;
        m_previewSupport = center.colliderId;
        hits[0] = hits[1] = center;
        // Keep both endpoints on the selected face, including at narrow edges.
        const auto centerPoint = center.collision.point;
        const float reach = std::hypot(centerPoint.x-position.x,centerPoint.z-position.z);
        if (reach > 1.f) {
            const float lateral = ((centerPoint.x-position.x)*right.x +
                (centerPoint.z-position.z)*right.z) / reach;
            const float vertical = (centerPoint.y-position.y)/reach;
            for (int side=0; side<2; ++side) {
                PhysicsRaycastHit adjacent{};
                if (probe(lateral+(side ? .16f : -.16f)/reach,vertical,adjacent) &&
                    adjacent.colliderId == center.colliderId &&
                    DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(
                        DirectX::XMLoadFloat3(&adjacent.collision.point),
                        DirectX::XMLoadFloat3(&centerPoint)))) < .4f) hits[side] = adjacent;
            }
        }
        return;
    }
    for (int side=0; side<2; ++side) {
        const float sign = side ? 1.f : -1.f;
        for (float spread : {.38f, .7f, 1.2f, 2.f}) {
            auto& hit = hits[side];
            if (!probe(sign*spread, (std::max)(.25f,slope), hit) &&
                !probe(sign*spread, slope, hit)) continue;
            // Reach higher on this same wall. Keep the original point if a
            // ledge, another building or the maximum wire length blocks it.
            AxisAlignedBoundingBox wall{};
            if (climb > 0.f && std::abs(hit.collision.normal.y) < .5f &&
                world.GetAxisAlignedBox(hit.colliderId, wall)) {
                const auto& point = hit.collision.point;
                const float reach = (point.x-position.x)*forward.x + (point.z-position.z)*forward.z;
                const float top = (std::min)(wall.maximum.y-.35f,position.y+std::clamp(.7f*reach,12.f,24.f));
                PhysicsRaycastHit raised{};
                if (reach > .01f && top > point.y &&
                    probe(sign*spread, (std::lerp(point.y,top,climb)-position.y)/reach, raised) &&
                    raised.colliderId == hit.colliderId) hit = raised;
            }
            break;
        }
    }
}

// Aim just inside a real hull part. A rotated ship's world-aligned bounds
// include empty water, especially near the bow and the tips of the cranes.
static DirectX::XMVECTOR VesselAimPoint(const OrientedBoundingBox& box, DirectX::FXMVECTOR preferred)
{
    using namespace DirectX;
    const auto center=XMLoadFloat3(&box.center);
    const auto rotation=XMLoadFloat4(&box.orientation);
    const auto extent=XMLoadFloat3(&box.extents);
    const auto limit=extent-XMVectorMin(extent*.5f,XMVectorReplicate(.3f));
    const auto local=XMVector3InverseRotate(preferred-center,rotation);
    return center+XMVector3Rotate(XMVectorClamp(local,-limit,limit),rotation);
}

// After passing the last ship a quay can still be just outside the normal
// fan of rays. Only hand off to a visible upright surface ahead of the player.
static void FindShoreHandoff(const PhysicsWorld& world, ColliderId ignored,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& heading,
    float reach, PhysicsRaycastHit (&hits)[2])
{
    using namespace DirectX;
    const float range=(std::min)(reach*1.8f,144.f);
    const auto origin=XMLoadFloat3(&position);
    const auto extent=XMVectorReplicate(range);
    AxisAlignedBoundingBox volume;
    XMStoreFloat3(&volume.minimum,origin-extent);
    XMStoreFloat3(&volume.maximum,origin+extent);
    std::vector<ColliderId> nearby;
    world.OverlapAabb(volume,nearby,ignored,ToCollisionMask(CollisionLayer::WireAnchor));
    const auto forward=XMLoadFloat3(&heading);
    const auto preferred=origin+forward*(reach*.6f)+XMVectorSet(0,12,0,0);
    float best=(std::numeric_limits<float>::max)();
    for (auto id : nearby) {
        AxisAlignedBoundingBox box;
        if ((world.GetCollisionLayers(id)&ToCollisionMask(CollisionLayer::Vessel)) ||
            !world.GetAxisAlignedBox(id,box) || box.maximum.y-box.minimum.y<8.f) continue;
        const auto low=XMLoadFloat3(&box.minimum), high=XMLoadFloat3(&box.maximum);
        const auto inset=XMVectorMin((high-low)*.25f,XMVectorReplicate(.25f));
        const auto delta=XMVectorClamp(preferred,low+inset,high-inset)-origin;
        const float ahead=XMVectorGetX(XMVector3Dot(delta,forward));
        const float distance=XMVectorGetX(XMVector3Length(delta));
        if (ahead<2.f || distance>range || XMVectorGetY(delta)<-reach*.5f) continue;
        const float score=distance-.35f*ahead;
        if (score>=best) continue;
        XMFLOAT3 dir;
        XMStoreFloat3(&dir,XMVector3Normalize(delta));
        PhysicsRaycastHit hit{};
        if (!world.Raycast({position,dir},distance,hit,ignored) || hit.colliderId!=id ||
            hit.collision.distance<3.f) continue;
        best=score;
        const int side=dir.x*heading.z-dir.z*heading.x>0 ? 1 : 0;
        hits[side]=hit;
        hits[1-side]={};
    }
}

// A thin mast can lie between the regular rays. Only extend the search when
// there is no normal shot and no street/roof below. The virtual pivot keeps
// its normal range. Preview and firing use the same unobstructed surface.
static void FindVesselSupports(const PhysicsWorld& world, ColliderId ignored,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& heading,
    float reach, PhysicsRaycastHit (&hits)[2])
{
    using namespace DirectX;
    constexpr auto vessel=ToCollisionMask(CollisionLayer::Vessel);
    const auto origin=XMLoadFloat3(&position);
    const auto front=XMLoadFloat3(&heading);
    const auto right=XMVectorSet(heading.z,0,-heading.x,0);
    PhysicsRaycastHit below{};
    const bool offshore=!hits[0].colliderId && !hits[1].colliderId &&
        (!world.Raycast({position,{0,-1,0}},NormalWireTargets::VesselReach(reach),below,ignored,
            ToCollisionMask(CollisionLayer::World)) || (world.GetCollisionLayers(below.colliderId)&vessel));
    const float range=offshore ? NormalWireTargets::VesselReach(reach) : reach;
    const auto extent=XMVectorReplicate(range);
    AxisAlignedBoundingBox volume;
    XMStoreFloat3(&volume.minimum,origin-extent);
    XMStoreFloat3(&volume.maximum,origin+extent);
    std::vector<ColliderId> nearby;
    world.OverlapAabb(volume,nearby,ignored,vessel);
    if (nearby.empty()) return;

    float scores[2]{};
    for (int side=0;side<2;++side)
        if (!hits[side].colliderId || (world.GetCollisionLayers(hits[side].colliderId)&vessel))
            scores[side]=(std::numeric_limits<float>::max)();
    PhysicsRaycastHit reserve{};
    int reserveSide=0;
    float reserveScore=(std::numeric_limits<float>::max)();
    const auto preferred=origin+front*(reach*.55f)+XMVectorSet(0,12,0,0);
    for (auto id : nearby) {
        if (!(world.GetCollisionLayers(id)&ToCollisionMask(CollisionLayer::WireAnchor))) continue;
        OrientedBoundingBox box;
        if (!world.GetOrientedBox(id,box)) {
            AxisAlignedBoundingBox bounds;
            if (!world.GetAxisAlignedBox(id,bounds)) continue;
            const auto lo=XMLoadFloat3(&bounds.minimum), hi=XMLoadFloat3(&bounds.maximum);
            XMStoreFloat3(&box.center,(lo+hi)*.5f);
            XMStoreFloat3(&box.extents,(hi-lo)*.5f);
        }
        const auto delta=VesselAimPoint(box,preferred)-origin;
        const float along=XMVectorGetX(XMVector3Dot(front,delta));
        const float across=XMVectorGetX(XMVector3Dot(right,delta));
        const float distance=XMVectorGetX(XMVector3Length(delta));
        if (distance>range+.5f || (along<2 && (!offshore || along<-.25f*std::abs(across)))) continue;
        const int side=across>0 ? 1 : 0;
        const float dh=XMVectorGetY(delta);
        // Keep local rigging ahead first, then the nearest forward ship.
        // A passing ship at the side is a last resort in the open channel.
        const bool fallback=along<2 || distance>reach+.5f;
        const float priority=fallback ? distance+(along<2 ? range : 0.f) : std::abs(along-reach*.55f);
        const float score=priority+.28f*std::abs(across)+
            1.6f*(std::max)(0.f,10.f-dh)+.5f*(std::max)(0.f,dh-18.f);
        if (score>=(fallback ? reserveScore : scores[side])) continue;
        XMFLOAT3 direction;
        XMStoreFloat3(&direction,XMVector3Normalize(delta));
        PhysicsRaycastHit hit{};
        if (!world.Raycast({position,direction},(std::min)(range,distance+.5f),hit,ignored) ||
            hit.colliderId!=id || hit.collision.distance<3.f) continue;
        if (fallback) {
            reserve=hit;
            reserveScore=score;
            reserveSide=side;
            continue;
        }
        hits[side]=hit;
        scores[side]=score;
    }
    if (!hits[0].colliderId && !hits[1].colliderId) {
        if (reserve.colliderId) hits[reserveSide]=reserve;
        else if (offshore) FindShoreHandoff(world,ignored,position,heading,reach,hits);
    }
    // A line pointing down to a passing hull cancels the lift from the
    // high line when their physical centre is used to start a swing.
    if (hits[0].colliderId && hits[1].colliderId) {
        const int low=hits[0].collision.point.y < hits[1].collision.point.y ? 0 : 1;
        if (hits[low].collision.point.y < position.y-5.f &&
            hits[1-low].collision.point.y > position.y+1.f &&
            (world.GetCollisionLayers(hits[low].colliderId)&vessel))
            hits[low]={};
    }
}

// Narrow pillars and roof edges can sit between the regular preview rays.
// Use the actual visible surface for the line; the exit tangent still drives the player.
static PhysicsRaycastHit FindAirShotSupport(const PhysicsWorld& world, ColliderId ignored,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& heading,
    const DirectX::XMFLOAT3& velocity, float reach)
{
    using namespace DirectX;
    const XMVECTOR origin = XMLoadFloat3(&position);
    const XMVECTOR forward = XMLoadFloat3(&heading);
    const XMVECTOR right = XMVectorSet(heading.z, 0.f, -heading.x, 0.f);
    const XMVECTOR preferred = origin + forward * (reach * .45f) + XMVectorSet(0, 8.f, 0, 0);
    AxisAlignedBoundingBox volume{};
    XMStoreFloat3(&volume.minimum, origin - XMVectorReplicate(reach));
    XMStoreFloat3(&volume.maximum, origin + XMVectorReplicate(reach));
    std::vector<ColliderId> nearby;
    world.OverlapAabb(volume, nearby, ignored, ToCollisionMask(CollisionLayer::WireAnchor));

    // Check visibility again where the player will shortly be. At a corner
    // stop the prediction just before the first wall instead of looking through it.
    XMFLOAT3 predicted = position;
    const auto motion = XMLoadFloat3(&velocity);
    const float speed = XMVectorGetX(XMVector3Length(motion));
    if (speed > 1.f) {
        const auto travel = motion / speed;
        XMFLOAT3 direction{};
        XMStoreFloat3(&direction, travel);
        float distance = (std::min)(speed * .16f, 6.f);
        PhysicsRaycastHit wall{};
        if (world.Raycast({position, direction}, distance, wall, ignored, ToCollisionMask(CollisionLayer::World)))
            distance = (std::max)(0.f, wall.collision.distance - .1f);
        XMStoreFloat3(&predicted, origin + travel * distance);
    }
    PhysicsRaycastHit best{};
    float bestScore = (std::numeric_limits<float>::max)();
    for (const ColliderId id : nearby) {
        AxisAlignedBoundingBox box{};
        if (!world.GetAxisAlignedBox(id, box)) {
            if (!world.GetColliderCenter(id, box.minimum)) continue;
            box.maximum = box.minimum;
        }
        const auto low = XMLoadFloat3(&box.minimum), high = XMLoadFloat3(&box.maximum);
        const auto inset = XMVectorMin((high - low) * .25f, XMVectorReplicate(.5f));
        XMVECTOR lastPoint = XMVectorZero();
        // The middle of a facade may be hidden by a near corner while its
        // outside edge is visible from exactly the same launch position.
        for (float spread : {0.f, .3f, -.3f}) {
            const auto point = XMVectorClamp(preferred + right * (reach * spread), low + inset, high - inset);
            if (spread != 0.f && XMVector3Equal(point, lastPoint)) continue;
            lastPoint = point;
            const auto offset = point - origin;
            if (XMVectorGetX(XMVector3LengthSq(offset)) < .001f ||
                XMVectorGetX(XMVector3Dot(offset, forward)) < -2.f) continue;
            XMFLOAT3 direction{};
            XMStoreFloat3(&direction, XMVector3Normalize(offset));
            PhysicsRaycastHit hit{};
            if (!world.Raycast({position, direction}, reach, hit, ignored) ||
                hit.colliderId != id || hit.collision.distance < 3.f) continue;
            const auto surface = XMLoadFloat3(&hit.collision.point);
            float score = XMVectorGetX(XMVector3Length(surface - preferred));
            const auto sight = surface - XMLoadFloat3(&predicted);
            const float length = XMVectorGetX(XMVector3Length(sight));
            PhysicsRaycastHit obstruction{};
            if (length > .05f) {
                XMStoreFloat3(&direction, sight / length);
                if (world.Raycast({predicted, direction}, length - .05f, obstruction, ignored) &&
                    obstruction.colliderId != id) score += 2.f * reach;
            }
            if (score < bestScore || (score == bestScore && id < best.colliderId)) {
                best = hit;
                bestScore = score;
            }
            if (spread == 0.f && score < 2.f * reach) break;
        }
    }
    return best;
}

void DualWireActionController::SetNeutralFlightHeading(float offset, bool released,
    const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& forward)
{
    m_neutralFlightYaw = offset;
    if (!released || !m_hasDriveTarget || !IsAnyAttached() || UsesSwingArc() || m_combatVisualMode) return;
    // Keep the remaining longitudinal reach (including a passed target). Only
    // move the virtual route laterally; the physical wire ends stay on their surfaces.
    const float yaw = std::atan2(forward.x,forward.z) + offset;
    const float x=std::sin(yaw), z=std::cos(yaw);
    const float along=(m_driveTarget.x-position.x)*x+(m_driveTarget.z-position.z)*z;
    m_driveTarget.x=position.x+x*along;
    m_driveTarget.z=position.z+z*along;
}

bool DualWireActionController::TryBridgeExit(
    const DirectX::XMFLOAT3& p, const DirectX::XMFLOAT3& v, bool pressed)
{
    auto& pass = m_bridgePass;
    const float travel = pass.Travel(p);
    const float forward = v.x * pass.heading.x + v.z * pass.heading.z;
    if (travel < pass.entry || forward < 2.f) {
        CancelBridgeJump();
        return false;
    }
    if (pressed) {
        pass.jumpRemaining = .30f;
        pass.jumpBoost = m_swingJump.SampleBoost(v);
    }
    if (!HasBufferedBridgeJump() || travel < pass.exit) return false;

    // 斜め進入後に横へ操舵すると、予定の通過距離を越えても体が桁の下に残る。
    // 実際の当たり判定が抜け、かつその縁から離れていることも確認する。
    return (v.x > 0.f && p.x + m_bridgeBodyLow.x > pass.deck.maximum.x) ||
           (v.x < 0.f && p.x + m_bridgeBodyHigh.x < pass.deck.minimum.x) ||
           (v.z > 0.f && p.z + m_bridgeBodyLow.z > pass.deck.maximum.z) ||
           (v.z < 0.f && p.z + m_bridgeBodyHigh.z < pass.deck.minimum.z);
}

std::optional<WireRelease> DualWireActionController::TrySwingJump(
    const Input& input, const Rigidbody& body, const DirectX::XMFLOAT3& position)
{
    const bool pressed = input.IsKeyPressed(VK_SPACE);
    if (!pressed && !HasBufferedBridgeJump()) return std::nullopt;
    const bool holdingWire = (m_leftWire.IsAttached() && input.IsKeyDown(m_leftWire.GetFireKey())) ||
        (m_rightWire.IsAttached() && input.IsKeyDown(m_rightWire.GetFireKey()));
    const bool bridge = IsBridgeSwing() && !IsPillarOrbit();
    if (!holdingWire || body.IsGrounded() || !body.IsUsingGravity() || !m_swingJump.Available() ||
        m_combatVisualMode || m_launchPending || m_launchReady || (UsesSwingArc() && !bridge) ||
        (!HasNormalTraversalArc() && !IsPullingPlayer())) {
        CancelBridgeJump();
        return std::nullopt;
    }

    std::optional<WireSwingJump::Boost> boost;
    if (bridge) {
        if (!TryBridgeExit(position, body.GetVelocity(), pressed)) return std::nullopt;
        boost = m_bridgePass.jumpBoost;
    } else if (!pressed) {
        CancelBridgeJump();
        return std::nullopt;
    }
    const auto release = m_swingJump.Begin(body.GetVelocity(), position.y, HighDiveReleaseCredit(), boost);
    Detach();
    m_normalArcAge = m_normalArcPending = -1.f;
    m_pendingSwingJump = release.velocity;
    return release;
}

WireInputResult DualWireActionController::UpdateInput(
    const Input& input,
    const Camera& camera,
    const DirectX::XMFLOAT3& playerPosition,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    bool launchAssistAllowed,
    bool wallLaunchAssistAllowed,
    const DirectX::XMFLOAT3& traversalVelocity, bool grounded, float deltaSeconds)
{
    const bool leftAttached = m_leftWire.IsAttached();
    const bool rightAttached = m_rightWire.IsAttached();
    const bool wasAttached = leftAttached || rightAttached;
    std::optional<WireRelease> release;
    if ((leftAttached && input.IsKeyReleased(m_leftWire.GetFireKey())) ||
        (rightAttached && input.IsKeyReleased(m_rightWire.GetFireKey()))) {
        WireRelease::Arc arc = WireRelease::Arc::None;
        if (IsBridgeSwing()) arc = WireRelease::Arc::Bridge;
        else if (UsesSwingArc()) arc = WireRelease::Arc::Swing;
        release = WireRelease{traversalVelocity, playerPosition.y, arc, HighDiveReleaseCredit()};
    }
    // 左右両方を離したときだけ、次の手動射出を新しいPullとして扱う。
    if (!input.IsKeyDown(m_leftWire.GetFireKey()) &&
        !input.IsKeyDown(m_rightWire.GetFireKey()))
    {
        m_swingSide=0; m_swingAge=0; m_swingDistance=m_swingTension=0;
        ResetPullTime();
        m_reconnectPending = false;
        if (m_lowRecoveryRemaining > 0.0f) m_relaunchLatched = false;
        m_lowRecoveryRemaining = 0.0f;
        m_groundContactTime = m_groundConnectionGap = 0;
    }
    m_descentRequested = (input.GetFlightVerticalIntent() < -.1f);
    m_ascentRequested = (input.GetFlightVerticalIntent() > .1f);
    if (!m_ascentRequested || !wasAttached) {
        m_climbShot = 0.f;
        m_climbShotPending = false;
    }
    m_neutralFlightPitch = std::abs(input.GetFlightVerticalIntent()) <= .1f;

    const auto leftRevision = m_leftWire.GetAttachmentRevision();
    const auto rightRevision = m_rightWire.GetAttachmentRevision();
    m_reeling = input.IsKeyDown('Q');
    m_extending = input.IsKeyDown('E');
    auto forward = camera.GetForwardDirection();
    const float horizontalInput = input.GetMoveX();
    m_pillarVerticalInput = input.GetMoveY();
    m_swingSteeringInput=std::clamp(std::abs(horizontalInput),0.f,1.f);
    const bool keyboardSteering = input.IsKeyDown('A') || input.IsKeyDown('D');
    const bool padModifier = input.IsGamepadConnected() && input.IsKeyDown(VK_GAMEPAD_LEFT_TRIGGER);
    const float stickX = input.GetStickMoveX();
    if (!m_turnActive || !wasAttached) {
        m_padOrbitControls = (padModifier && std::abs(stickX) >= .55f) ||
            (input.IsGamepadConnected() && !input.IsMouseCaptured() && !keyboardSteering);
    }
    const float keyboardX = float(input.IsKeyDown('D')) - float(input.IsKeyDown('A'));
    m_turnInput = m_padOrbitControls ? (padModifier ? stickX : 0.f) : keyboardX;
    const float yaw = std::atan2(forward.x, forward.z) + (m_stickTurnsHeading ? 0.f : DirectX::XMConvertToRadians(30.f)*horizontalInput);
    const float driveYaw=yaw+(horizontalInput==0.f && wasAttached && !UsesSwingArc() ? m_neutralFlightYaw : 0.f);
    m_controlDirection = {std::sin(driveYaw), 0.0f, std::cos(driveYaw)};

    m_leftWire.SetSwingSearch(IsSwingPrototype());
    m_rightWire.SetSwingSearch(IsSwingPrototype());
    m_leftWire.SetTraversalVelocity(traversalVelocity);
    m_rightWire.SetTraversalVelocity(traversalVelocity);
    m_leftWire.SetShotHeightBoost(m_highAnchorPending ? 4.0f : 0.0f);
    m_rightWire.SetShotHeightBoost(m_highAnchorPending ? 4.0f : 0.0f);

    if (IsSwingPrototype()) {
        PhysicsRaycastHit targets[2]{};
        // Allow another manual shot after the 0.4 s level arc. Holding the
        // button or losing one of the two lines must not renew the arc.
        const bool canClimb = m_continuousTraversal && m_normalArcEnabled && m_normalArcStrength > 0.f &&
            !wasAttached && !m_reconnectPending && !grounded && !launchAssistAllowed &&
            !wallLaunchAssistAllowed && m_ascentRequested && !m_extending &&
            m_normalArcCooldown <= NormalArcCooldown - LevelArcDuration + .0001f;
        const float threshold = std::clamp(Input::verticalIntentThreshold,.15f,.6f);
        const float climbInput = canClimb ? m_flowClimbAssist *
            std::clamp((input.GetMoveY()-threshold)/(.9f-threshold),0.f,1.f) : 0.f;
        const float climb = climbInput * LevelClimbWeight(-traversalVelocity.y);
        const float pitch = forward.y / (std::max)(.1f, std::hypot(forward.x, forward.z));
        const float aimYaw = yaw + m_nextShotYawOffset;
        const DirectX::XMFLOAT3 aim{std::sin(aimYaw),0,std::cos(aimYaw)};
        m_turnPreview = (m_padOrbitControls || m_inputOrbitEnabled) && std::abs(m_turnInput)>=.55f &&
            FindInputOrbitTargets(physicsWorld,ignoredColliderId,playerPosition,
                {std::sin(std::atan2(forward.x,forward.z)+m_nextShotYawOffset),0,
                 std::cos(std::atan2(forward.x,forward.z)+m_nextShotYawOffset)},
                traversalVelocity,targets);
        if (!m_turnPreview) {
            FindTrialTargets(physicsWorld, ignoredColliderId, playerPosition, aim, pitch, climb, targets);
        }
        const bool normalFlight = !m_turnPreview && !m_sharedPreview && !UsesSwingArc() && !padModifier &&
            !grounded && !launchAssistAllowed && !wallLaunchAssistAllowed && !IsSwingLaunchWaiting();
        // New mode uses input to enter an orbit, not the old pillar capture.
        if (!m_turnPreview && (m_padOrbitControls || m_inputOrbitEnabled) && m_pillarPreview) {
            m_sharedPreview=m_pillarPreview=false;
        }
        // A valid side request may transfer the inside line during a held normal shot.
        const int inside=m_turnInput>0.f ? 1 : 0;
        const bool transfer=m_padOrbitControls && m_turnPreview && wasAttached && !UsesSwingArc() &&
            !grounded && !m_launchPending && !m_launchReady && std::hypot(traversalVelocity.x,traversalVelocity.z)>=4.f &&
            input.IsKeyDown(VK_LBUTTON);
        const int leftKey = m_leftWire.GetFireKey(), rightKey = m_rightWire.GetFireKey();
        const bool leftHeld = input.IsKeyDown(leftKey), rightHeld = input.IsKeyDown(rightKey);
        if (wasAttached || grounded || (!leftHeld && !rightHeld))
            m_airShotBufferRemaining = 0.f;
        else if (input.IsKeyPressed(leftKey) || input.IsKeyPressed(rightKey)) {
            m_airShotBufferRemaining = .18f;
            m_bufferedShotHeading = aim;
        } else if (aim.x * m_bufferedShotHeading.x + aim.z * m_bufferedShotHeading.z < .7071f) {
            // A deliberate change of course cancels an old press.
            m_airShotBufferRemaining = 0.f;
        }
        const bool pendingShot = m_airShotBufferRemaining > 0.f;
        if (normalFlight) {
            FindVesselSupports(physicsWorld,ignoredColliderId,playerPosition,aim,m_maximumWireDistance,targets);
            m_normalTargets.Update(physicsWorld, ignoredColliderId, playerPosition, aim,
                m_maximumWireDistance, horizontalInput, input.GetMoveY(), deltaSeconds, targets,
                pendingShot && m_ascentRequested);
        } else {
            m_normalTargets = {};
        }
        if (pendingShot && !(leftHeld && targets[0].colliderId) && !(rightHeld && targets[1].colliderId)) {
            const auto hit = FindAirShotSupport(physicsWorld, ignoredColliderId, playerPosition, aim,
                traversalVelocity, m_maximumWireDistance);
            if (hit.colliderId != InvalidColliderId) {
                const auto& p = hit.collision.point;
                const bool onRight = (p.x - playerPosition.x) * aim.z > (p.z - playerPosition.z) * aim.x;
                targets[rightHeld && (!leftHeld || onRight) ? 1 : 0] = hit;
                m_sharedPreview = m_pillarPreview = m_turnPreview = false;
                m_bridgePreview = {};
            }
        }
        using Request = WireActionController::ManualShot;
        const auto request = [&](int side, bool held) {
            if (transfer && side == inside) return Request::Transfer;
            return pendingShot && held ? Request::Fire : Request::Preview;
        };
        m_leftWire.UpdateInput(input, camera, playerPosition, physicsWorld, ignoredColliderId, &targets[0], request(0, leftHeld));
        m_rightWire.UpdateInput(input, camera, playerPosition, physicsWorld, ignoredColliderId, &targets[1], request(1, rightHeld));
        if (!wasAttached && IsAnyAttached()) {
            m_airShotBufferRemaining = 0.f;
            m_turnActive=false; m_turnHold=m_turnWeight=0.f; m_turnSide=0.f;
            m_controlDirection = aim;
            const float forwardYaw = std::atan2(forward.x,forward.z) + m_nextShotYawOffset;
            const float planar = std::hypot(forward.x,forward.z);
            forward.x = planar * std::sin(forwardYaw);
            forward.z = planar * std::cos(forwardYaw);
            m_sharedShot = m_sharedPreview;
            // 跳躍直後も狙った支点には接続できる。上昇入力による追加の弧だけ抑える。
            if (pendingShot && !m_sharedShot && climb > 0.f && !m_swingJump.ProtectsTakeoff()) {
                m_climbShot = climbInput;
                m_climbShotPending = true;
            }
            m_bridgePass = m_bridgePreview;
            m_pillarShot = m_pillarPreview;
            m_pillarCenter = m_previewCenter;
            m_pillarClearance = m_previewClearance;
            m_pillarRadius = m_pillarTurnRate = 0;
            m_swingLoaded = false;
            DirectX::XMFLOAT3 support{};
            m_diveShot = !grounded && traversalVelocity.y < -1.f &&
                TryGetPhysicalAnchorCenter(support) && support.y > playerPosition.y+1.f;
            m_diveCaught = false;
            m_diveTurnRemaining = 0;
        }
    } else {
        // 左右は独立した見た目を保ちつつ、同じ地点へ重ならないよう順番に探索する。
        if (m_rightWire.IsAttached())
            m_leftWire.SetPairedAnchorConstraint(
                true, m_rightWire.GetAnchorPoint(), m_minimumPhysicalAnchorSeparation);

        m_leftWire.UpdateInput(
            input,
            camera,
            playerPosition,
            physicsWorld,
            ignoredColliderId);

        m_leftWire.SetPairedAnchorConstraint(false);

        if (m_leftWire.IsAttached())
            m_rightWire.SetPairedAnchorConstraint(
                true, m_leftWire.GetAnchorPoint(), m_minimumPhysicalAnchorSeparation);

        m_rightWire.UpdateInput(
            input,
            camera,
            playerPosition,
            physicsWorld,
            ignoredColliderId);
        m_rightWire.SetPairedAnchorConstraint(false);
    }
    m_leftWire.SetShotHeightBoost(0);
    m_rightWire.SetShotHeightBoost(0);
    // Consume only on a successful new attachment, not while waiting or missing.
    if (leftRevision != m_leftWire.GetAttachmentRevision() ||
        rightRevision != m_rightWire.GetAttachmentRevision()) m_highAnchorPending = false;

    const bool isAttached =
        IsAnyAttached();
    if (!isAttached) {
        m_turnActive=false; m_turnHold=m_turnWeight=0.f; m_turnSide=0.f;
    }

    const bool compositionChanged =
        leftAttached != m_leftWire.IsAttached() ||
        rightAttached != m_rightWire.IsAttached() ||
        leftRevision != m_leftWire.GetAttachmentRevision() ||
        rightRevision != m_rightWire.GetAttachmentRevision();
    if (isAttached && compositionChanged)
    {
        UpdateVirtualLength(playerPosition, !wasAttached);
        // A changed virtual anchor must not inherit a previous pass judgement.
        m_wireConnectedTime = 0.0f;
        m_anchorBehindTime = 0.0f;
    }
    else if (!isAttached) m_virtualReel.Clear();

    // 未接続から接続状態へ変化した瞬間
    if (!wasAttached && isAttached)
    {
        m_wirePull = {};
        m_continuousShot=m_continuousTraversal && !grounded && !wallLaunchAssistAllowed;
        m_carryDescending = false;
        m_carryTime = 0.f;
        m_previousPlanarSpeed = 0.f;
        const bool continuing = m_reconnectPending;
        m_reconnectPending = false;
        const float previousClimbHeight = m_climbTargetHeight;
        const bool previousClimbComplete = m_climbComplete;
        const float previousClimbFade = m_climbFadeRemaining;
        // The aim point drives propulsion; real anchors still support the rope.
        // Capture height once so merely tilting the camera cannot sustain ascent.
        DirectX::XMFLOAT3 anchor{};
        TryGetPhysicalAnchorCenter(anchor);
        const float aimDistance = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Length(
            DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&anchor), DirectX::XMLoadFloat3(&playerPosition)))),
            3.0f, m_maximumWireDistance);
        PhysicsRaycastHit aimHit{};
        if (physicsWorld.Raycast({camera.GetPosition(), forward}, m_maximumWireDistance,
            aimHit, ignoredColliderId, ToCollisionMask(CollisionLayer::WireAnchor)))
            m_driveTarget = aimHit.collision.point;
        else
            m_driveTarget = {playerPosition.x + forward.x * aimDistance,
                playerPosition.y + forward.y * aimDistance, playerPosition.z + forward.z * aimDistance};
        // Capture a raised goal once per shot, independently of surface anchors.
        // Cap assisted height so distant scenery cannot sustain an endless climb.
        const float horizontalGoalDistance = std::hypot(
            m_driveTarget.x - playerPosition.x, m_driveTarget.z - playerPosition.z);
        const bool deliberateClimb = forward.y > std::sin(DirectX::XMConvertToRadians(15.0f)) || (input.GetFlightVerticalIntent() > .1f);
        m_shotDeliberateClimb = deliberateClimb;
        m_gentleAirConnection = (continuing || !(launchAssistAllowed && !m_launchAssistUsed)) &&
            !wallLaunchAssistAllowed && !deliberateClimb;
        const float assistedRise = m_gentleAirConnection ? 4.5f : std::clamp(horizontalGoalDistance *
            std::tan(DirectX::XMConvertToRadians(25.0f)), 16.0f, 18.0f);
        m_climbTargetHeight = (std::max)(m_driveTarget.y, playerPosition.y + assistedRise);
        if (continuing && !deliberateClimb && !wallLaunchAssistAllowed)
            m_climbTargetHeight = (std::min)(m_climbTargetHeight, previousClimbHeight);
        // The height budget must not lift a nearby aim point straight overhead.
        // Keep the virtual rope ahead, while real wire endpoints remain on surfaces.
        const float baseReach = (std::max)(24.0f, horizontalGoalDistance);
        const float forwardHorizontal = std::hypot(forward.x, forward.z);
        const float headingX = forwardHorizontal > 0.001f ? forward.x / forwardHorizontal : m_controlDirection.x;
        const float headingZ = forwardHorizontal > 0.001f ? forward.z / forwardHorizontal : m_controlDirection.z;
        m_straightShotStrength = 0.0f;
        const float planarSpeed = std::hypot(traversalVelocity.x, traversalVelocity.z);
        if (!UsesSwingArc() && !m_combatVisualMode && !grounded && !wallLaunchAssistAllowed &&
            forwardHorizontal > 0.5f && planarSpeed > 15.0f)
        {
            const float alignment = (traversalVelocity.x * headingX + traversalVelocity.z * headingZ) / planarSpeed;
            m_straightShotStrength = std::clamp((planarSpeed - 15.0f) / 15.0f, 0.0f, 1.0f) *
                std::clamp((alignment - 0.85f) / 0.15f, 0.0f, 1.0f);
        }
        const float reachExtension = (std::min)(14.0f, (std::max)(0.0f, m_maximumWireDistance - baseReach));
        const float horizontalReach = baseReach + reachExtension * m_straightShotStrength;
        const float aimedPitch = std::atan2(forward.y, forwardHorizontal);
        const float maximumGoalPitch = std::clamp(aimedPitch,
            DirectX::XMConvertToRadians(25.0f), DirectX::XMConvertToRadians(60.0f));
        m_driveTarget = {playerPosition.x + headingX * horizontalReach,
            playerPosition.y + (std::min)(m_climbTargetHeight - playerPosition.y,
                baseReach * std::tan(maximumGoalPitch)),
            playerPosition.z + headingZ * horizontalReach};
        m_hasDriveTarget = true;
        // ここから移動と制約に使う仮想支点は、左右実支点の中点ではなく射出時の進行目標。
        UpdateVirtualLength(playerPosition, true);
        m_climbComplete = continuing && !deliberateClimb && !wallLaunchAssistAllowed && previousClimbComplete;
        m_climbFadeRemaining = m_climbComplete ? previousClimbFade : 0.0f;
        if (!continuing) m_pullElapsedTime = 0.0f;
        m_reconnectBlendRemaining = continuing ? m_reconnectBlendDuration : 0.0f;
        m_wireConnectedTime = 0.0f;
        // 通常離陸は空中で1回だけ
        // 壁離脱アシストは通常離陸の使用状態に関係なく許可する。
        const bool canUseLaunchAssist =
            (
                !continuing && launchAssistAllowed &&
                !m_launchAssistUsed
                ) ||
            wallLaunchAssistAllowed;

        m_swingGroundLaunch = IsSwingPrototype() && grounded && !wallLaunchAssistAllowed;
        if (canUseLaunchAssist)
        {
            // 離陸アシストの待機を開始
            m_launchDelayRemainingTime =
                m_swingGroundLaunch ? m_swingLaunchDelay : m_launchDelay;
            // Reserve the rest of the existing delay for the planted crouch.
            const float lastStep = (std::min)(.22f, .5f * m_launchDelayRemainingTime);
            m_groundPlantHoldTime = m_launchDelayRemainingTime - lastStep;

            m_launchPending =
                m_launchDelayRemainingTime > 0.0f;

            // 遅延が0なら即座に離陸可能
            m_launchReady =
                !m_launchPending;
        }
        else
        {
            // 普通の滞空中や使用済みの場合は離陸アシストを予約しない
            m_launchDelayRemainingTime =
                0.0f;

            m_launchPending =
                false;

            m_launchReady =
                false;
        }

        // 仮想アンカーへの通常の牽引は離陸アシストの可否に関係なく開始する
        m_pullDelayRemainingTime =
            continuing ? 0.0f : m_pullDelay;
    }
    else if (!isAttached)
    {
        CancelBridgeJump();
        if (wasAttached && (input.IsKeyDown(m_leftWire.GetFireKey()) || input.IsKeyDown(m_rightWire.GetFireKey())))
            m_reconnectPending = true;
        m_hasDriveTarget = false;
        m_wireConnectedTime = 0.0f;
        m_launchDelayRemainingTime =
            0.0f;

        m_launchPending =
            false;

        m_launchReady =
            false;

        m_pullDelayRemainingTime =
            0.0f;
    }
    // Sample the edge even during slack or before firing. A stick already held
    // through the catch must remain ordinary steering until deliberately pushed again.
    const int deepSide = std::abs(stickX) >= DeepStickThreshold ? (stickX > 0.f ? 1 : -1) : 0;
    const bool freshPush = deepSide != m_previousDeepStickSide;
    m_previousDeepStickSide = deepSide;
    const auto& insideWire = deepSide > 0 ? m_rightWire : m_leftWire;
    const auto previousRevision = deepSide > 0 ? rightRevision : leftRevision;
    const bool canHold = m_padOrbitControls && !padModifier && IsSwingPrototype() &&
        wasAttached && !grounded && !m_launchPending && !m_launchReady && !UsesSwingArc() &&
        (HasNormalTraversalArc() || IsPullingPlayer()) && deepSide != 0 &&
        insideWire.IsAttached() && insideWire.GetAttachmentRevision() == previousRevision;
    if (freshPush || !canHold) {
        m_attachedTurnElapsed = 0.f;
        m_attachedTurnStick = 0.f;
    }
    if (canHold && (m_attachedTurnStick != 0.f || (freshPush &&
        CanEnterInputOrbit(playerPosition,traversalVelocity,insideWire.GetAnchorPoint(),float(deepSide)))))
        m_attachedTurnStick = stickX;
    return {!wasAttached && isAttached, isAttached ? std::nullopt : release};
}

void DualWireActionController::SetAutomaticAnchorSwitch(
    float switchDistance,
    float behindDotThreshold,
    float minimumSpeed)
{
    m_automaticSwitchDistance =
        (std::max)(
            switchDistance,
            0.0f);

    m_anchorBehindDotThreshold =
        std::clamp(
            behindDotThreshold,
            -1.0f,
            1.0f);

    m_minimumAutomaticSwitchSpeed =
        (std::max)(
            minimumSpeed,
            0.0f);
}

void DualWireActionController::UpdateSkillTurn(Rigidbody& body,const DirectX::XMFLOAT3& p,float dt,bool blocked)
{
    const auto v=body.GetVelocity();
    m_skillPeak=(std::max)(m_skillPeak,p.y);
    m_skillCooldown=(std::max)(0.f,m_skillCooldown-dt);
    if(m_skillUsed) {
        m_skillLow=(std::min)(m_skillLow,p.y);
        // Require real ascent, not just a velocity sign change at a collision.
        if(v.y>2.f && p.y>=m_skillLow+1.f)m_skillHasRisen=true;
    }
    if(body.IsGrounded() || (m_skillHasRisen && v.y < -2.f &&
        p.y<m_skillPeak-2.f && m_skillCooldown<=0.f)) {
        m_skillUsed=m_skillHasRisen=false;m_skillPeak=m_skillLow=p.y;
    }
    const bool eligible=m_skillEnabled && m_skillStrength>0.f && !blocked &&
        IsAnyAttached() && !m_combatVisualMode && body.IsUsingGravity() && !body.IsGrounded() &&
        !m_extending && !m_launchPending && !m_launchReady &&
        (UsesSwingArc()?IsBridgeSwing():(m_normalArcEnabled && m_normalArcStrength>0.f));
    if(!eligible) {
        m_skillDescent=m_skillDrop=m_skillGrace=m_skillPending=m_skillRemaining=m_skillWeight=0.f;
        return;
    }
    m_skillRemaining=(std::max)(0.f,m_skillRemaining-dt);
    m_skillPending=(std::max)(0.f,m_skillPending-dt);
    if(m_skillRemaining<=0.f && m_skillPending<=0.f)m_skillWeight=0.f;
    // Holding S cannot freeze the input window after actual descent stops.
    m_skillGrace=(std::max)(0.f,m_skillGrace-dt);
    if(m_skillGrace<=0.f)m_skillDescent=m_skillDrop=0.f;
    if(m_descentRequested) {
        m_skillPending=m_skillRemaining=m_skillWeight=0.f;
        if(!m_skillUsed && v.y < -2.f) {
            m_skillDescent+=dt;m_skillDrop+=-v.y*dt;m_skillGrace=m_skillWindow;
        }
        return;
    }
    if(m_skillGrace<=0.f) {m_skillDescent=m_skillDrop=0.f;return;}
    const float planar=std::hypot(v.x,v.z);
    const float pitch=std::atan2(v.y,planar);
    // A broad bottom window, not a frame-perfect input. The existing bridge
    // route still owns clearance; early W can wait until the line is loaded.
    const bool safeBridge=!UsesSwingArc() || (m_swingLoaded &&
        (!m_bridgePass.active || p.y<m_bridgePass.ceiling-1.f));
    if(!m_skillUsed && m_ascentRequested && m_skillDescent>=.18f && m_skillDrop>=1.f &&
        planar>=8.f && std::abs(pitch)<DirectX::XMConvertToRadians(25.f) && safeBridge) {
        const float timing=1.f-.5f*std::abs(pitch)/DirectX::XMConvertToRadians(25.f);
        m_skillWeight=m_skillStrength*timing;
        m_skillPending=.8f;m_skillRemaining=0.f;m_skillUsed=true;m_skillCooldown=1.5f;
        m_skillHasRisen=false;m_skillLow=m_skillPeak=p.y;
        m_skillDescent=m_skillDrop=m_skillGrace=0.f;
        if(!UsesSwingArc() && m_normalArcAge<0.f) {
            m_normalArcUsed=false;m_normalArcPending=0.f;
        }
    }
}

void DualWireActionController::UpdateBottomCarry(Rigidbody& body, float dt, bool eligible)
{
    const auto v = body.GetVelocity();
    const float planar = std::hypot(v.x, v.z);
    if (!eligible || body.IsGrounded() || m_descentRequested || planar < 8.f) {
        m_carryDescending = false;
        m_carryTime = 0.f;
    } else if (v.y < -2.f) {
        m_carryDescending = true;
        m_carryTime = 0.f;
    } else if (v.y > 0.f) {
        constexpr float duration = .25f;
        if (m_carryDescending) {
            m_carryDescending = false;
            m_carryTime = duration;
        }
        const float loss = m_previousPlanarSpeed - planar;
        const float shallow = std::clamp(1.f - v.y / (planar * .6f), 0.f, 1.f);
        if (loss > 0.f && m_carryTime > 0.f && shallow > 0.f) {
            const float weight = UsesSwingArc() ? .25f : .4f;
            const float gain = (std::min)(loss * weight, 10.f * dt) * shallow * m_carryTime / duration;
            body.SetVelocity(v.x + v.x / planar * gain, v.y, v.z + v.z / planar * gain);
        }
        if (shallow <= 0.f) m_carryTime = 0.f;
    }
    m_carryTime = (std::max)(0.f, m_carryTime - dt);
    const auto result = body.GetVelocity();
    m_previousPlanarSpeed = std::hypot(result.x, result.z);
}

void DualWireActionController::FixedUpdate(
    Rigidbody& rigidbody,
    Transform& transform,
    float fixedDeltaSeconds,
    bool preserveAttachment, bool applyMovement, const WireTurnClearance* clearance)
{
    m_upwardPullAcceleration = 0.0f;
    if (m_combatVisualMode) return; // CombatController alone owns combat movement.
    if (fixedDeltaSeconds <= 0.0f)
    {
        return;
    }

    if (HasBufferedBridgeJump()) {
        if (!applyMovement || preserveAttachment || rigidbody.IsGrounded() || !IsBridgeSwing())
            CancelBridgeJump();
        else
            m_bridgePass.jumpRemaining = (std::max)(0.f, m_bridgePass.jumpRemaining - fixedDeltaSeconds);
    }

    // 物理更新より先に再射出していても、確定した跳躍は一度だけ反映する。
    if (m_pendingSwingJump) {
        if (applyMovement && !preserveAttachment &&
            !rigidbody.IsGrounded() && rigidbody.IsUsingGravity())
            rigidbody.SetVelocity(*m_pendingSwingJump);
        m_pendingSwingJump.reset();
    }

    // -----------------------------------------
    // アンカーの自動切り替え判定
    // -----------------------------------------

    if (IsAnyAttached() && !preserveAttachment && !IsSwingPrototype())
    {
        DirectX::XMFLOAT3 virtualAnchor{};

        if (TryGetVirtualAnchor(
            virtualAnchor))
        {
            const DirectX::XMFLOAT3
                playerPosition =
                transform.GetPosition();

            const DirectX::XMVECTOR toAnchor =
                DirectX::XMVectorSubtract(
                    DirectX::XMLoadFloat3(&virtualAnchor),
                    DirectX::XMLoadFloat3(&playerPosition));

            const float distanceToAnchor =
                DirectX::XMVectorGetX(
                    DirectX::XMVector3Length(toAnchor));

            // Near-anchor release remains immediate to avoid pulling through geometry.
            bool shouldSwitchAnchor =
                distanceToAnchor <=
                m_automaticSwitchDistance;

            const DirectX::XMFLOAT3 velocity =
                rigidbody.GetVelocity();

            const DirectX::XMVECTOR velocityVector =
                DirectX::XMLoadFloat3(&velocity);

            const float speed =
                DirectX::XMVectorGetX(
                    DirectX::XMVector3Length(velocityVector));

            // 十分な速度があるときだけアンカーを通過したか判定する
            bool anchorBehind = false;
            if (!shouldSwitchAnchor &&
                m_wireConnectedTime >= m_attachmentGraceTime &&
                speed >=
                m_minimumAutomaticSwitchSpeed &&
                distanceToAnchor > 0.0001f)
            {
                const float inverseSpeed =
                    1.0f / speed;

                const float inverseDistance =
                    1.0f / distanceToAnchor;

                // 元の乗算順を保って進行方向とアンカー方向の内積を求める
                const float directionDot =
                    DirectX::XMVectorGetX(
                        DirectX::XMVector3Dot(
                            DirectX::XMVectorScale(
                                DirectX::XMVectorMultiply(
                                    DirectX::XMVectorScale(
                                        velocityVector,
                                        inverseSpeed),
                                    toAnchor),
                                inverseDistance),
                            DirectX::XMVectorSplatOne()));

                // Assisted level travel can pass below an elevated goal while
                // the full 3D dot still points toward it. Retire that old goal
                // after a horizontal pass, but preserve intentionally aimed climbs.
                const float horizontalSpeed = std::hypot(velocity.x,velocity.z);
                if (m_hasDriveTarget && !m_shotDeliberateClimb &&
                    horizontalSpeed >= (std::max)(.001f,m_minimumAutomaticSwitchSpeed))
                {
                    const float dx=virtualAnchor.x-playerPosition.x;
                    const float dz=virtualAnchor.z-playerPosition.z;
                    const float horizontalDistance=std::hypot(dx,dz);
                    const float forwardDistance=(dx*velocity.x+dz*velocity.z)/horizontalSpeed;
                    if (horizontalDistance > .001f && forwardDistance < -1.f &&
                        forwardDistance/horizontalDistance < m_anchorBehindDotThreshold)
                        anchorBehind = true;
                }

                // アンカーが進行方向の後ろ側へ回ったら通過したと判断
                if (directionDot <
                    m_anchorBehindDotThreshold)
                {
                    anchorBehind = true;
                }
            }

            m_anchorBehindTime = anchorBehind ? m_anchorBehindTime + fixedDeltaSeconds : 0.0f;
            shouldSwitchAnchor = shouldSwitchAnchor ||
                (anchorBehind && m_anchorBehindTime + 0.000001f >= m_behindConfirmationTime);

            if (shouldSwitchAnchor)
            {
                // 速度は維持しワイヤーだけを解除する
                DetachWires();
            }
        }
    }
    else m_anchorBehindTime = 0.0f;

    // 実ワイヤーは再接続待機だけ更新。移動用の巻き取りは仮想の1本だけ。
    m_airShotBufferRemaining = (std::max)(0.f, m_airShotBufferRemaining - fixedDeltaSeconds);
    m_leftWire.UpdateConnectionTimers(fixedDeltaSeconds);
    m_rightWire.UpdateConnectionTimers(fixedDeltaSeconds);
    UpdateBottomCarry(rigidbody, fixedDeltaSeconds, IsAnyAttached() && applyMovement &&
        !preserveAttachment && !m_launchPending && !m_launchReady &&
        (!UsesSwingArc() || (!m_pillarShot && m_bridgePass.exit > 0.f)));
    if (!applyMovement)
    {
        m_launchPending = m_launchReady = false;
        m_launchDelayRemainingTime = m_pullDelayRemainingTime = 0.0f;
        m_wireConnectedTime += fixedDeltaSeconds;
        return;
    }
    if (IsAnyAttached() && !IsSwingLaunchWaiting())
        m_virtualReel.Update(fixedDeltaSeconds, m_reeling, m_extending, m_maximumWireDistance);

    // -----------------------------------------
    // 離陸待機時間の更新
    // -----------------------------------------

    if (IsAnyAttached() &&
        m_launchPending)
    {
        const float launchDelayTime =
            (std::min)(
                fixedDeltaSeconds,
                m_launchDelayRemainingTime);

        const auto groundLaunch = GetGroundLaunchPreparation();
        if (groundLaunch.IsActive() && rigidbody.IsGrounded() && !preserveAttachment) {
            const float stepRemaining = groundLaunch.lastStepRemaining;
            const float keep = stepRemaining > launchDelayTime ? 1.f - launchDelayTime / stepRemaining : 0.f;
            const auto velocity = rigidbody.GetVelocity();
            rigidbody.SetVelocity(velocity.x * keep, velocity.y, velocity.z * keep);
        }

        m_launchDelayRemainingTime -=
            launchDelayTime;

        if (m_launchDelayRemainingTime <=
            0.0f)
        {
            m_launchDelayRemainingTime =
                0.0f;

            m_launchPending =
                false;

            m_launchReady =
                true;
        }
    }

    if (!IsAnyAttached())
    {
        m_swingSide=0; m_swingDistance=m_swingTension=0;
        m_wireConnectedTime = 0.0f;
        m_launchDelayRemainingTime =
            0.0f;

        m_launchPending =
            false;

        m_launchReady =
            false;

        m_pullDelayRemainingTime =
            0.0f;

        return;
    }

    if (IsSwingPrototype() && m_swingGroundLaunch && (m_launchPending || m_launchReady)) return;
    if (IsSwingPrototype() && (m_padOrbitControls || m_inputOrbitEnabled || m_turnActive) && !m_sharedShot &&
        UpdateInputOrbit(rigidbody,transform,fixedDeltaSeconds,clearance)) return;
    if (UsesSwingArc() && m_pillarShot) {
        UpdatePillarOrbit(rigidbody,transform,fixedDeltaSeconds,clearance);
        return;
    }
    if (UsesSwingArc()) {
        UpdateSwing(rigidbody,transform,fixedDeltaSeconds);
        if (IsAnyAttached()) GuideBridgeEntry(rigidbody,transform.GetPosition(),fixedDeltaSeconds);
        return;
    }

    // -----------------------------------------
    // 接続直後の加速待機
    // -----------------------------------------

    m_wireConnectedTime += fixedDeltaSeconds;

    float pullDeltaSeconds =
        fixedDeltaSeconds;

    if (m_pullDelayRemainingTime >
        0.0f)
    {
        const float delayTime =
            (std::min)(
                pullDeltaSeconds,
                m_pullDelayRemainingTime);

        m_pullDelayRemainingTime -=
            delayTime;

        pullDeltaSeconds -=
            delayTime;
    }

    if (pullDeltaSeconds <= 0.0f)
    {
        return;
    }

    // 固定更新区間の中央で評価し、現在速度には加算だけを行う。
    const float pullMultiplier = CalculatePullMultiplier(
        m_pullElapsedTime + pullDeltaSeconds * 0.5f);
    m_pullElapsedTime += pullDeltaSeconds;

    // -----------------------------------------
    // 仮想アンカー方向への加速
    // -----------------------------------------

    DirectX::XMFLOAT3 virtualAnchor{};

    if (!TryGetVirtualAnchor(
        virtualAnchor))
    {
        return;
    }

    const DirectX::XMFLOAT3 playerPosition =
        transform.GetPosition();

    const DirectX::XMVECTOR toAnchor =
        DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&virtualAnchor),
            DirectX::XMLoadFloat3(&playerPosition));

    const float distanceSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector3LengthSq(toAnchor));

    constexpr float epsilon =
        0.000001f;

    if (distanceSquared <= epsilon)
    {
        return;
    }

    const float distance =
        DirectX::XMVectorGetX(
            DirectX::XMVectorSqrt(
                DirectX::XMVectorReplicate(distanceSquared)));

    const float inverseDistance =
        1.0f /
        distance;

    // 元の「長さの逆数を掛ける」正規化を維持する
    DirectX::XMVECTOR direction =
        DirectX::XMVectorScale(
            toAnchor,
            inverseDistance);

    if (m_hasDriveTarget)
    {
        const auto toTarget = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&m_driveTarget),
            DirectX::XMLoadFloat3(&playerPosition));
        const float targetDistance = DirectX::XMVectorGetX(DirectX::XMVector3Length(toTarget));
        if (targetDistance > 0.001f)
        {
            const auto targetDirection = DirectX::XMVectorScale(toTarget, 1.0f / targetDistance);
            const float y = std::clamp(DirectX::XMVectorGetY(targetDirection), -0.95f, 0.95f);
            const float horizontal = std::sqrt(1.0f - y*y);
            auto intent = DirectX::XMVectorSet(m_controlDirection.x * horizontal, y,
                m_controlDirection.z * horizontal, 0.0f);
            // Retain a small contribution from the physical support, while giving
            // the requested route priority over asymmetric building placement.
            direction = DirectX::XMVector3Normalize(DirectX::XMVectorLerp(direction, intent, m_controlPullWeight));
        }
    }

    DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();
    const auto speedLimitDirection = direction;

    // End this shot's upward propulsion once its ballistic apex reaches the
    // captured height. Do not restart it while falling: that creates hovering.
    // A fresh shot captures a new height and restores the climb budget.
    if (m_hasDriveTarget && rigidbody.IsUsingGravity() && rigidbody.GetGravity().y < -0.001f)
    {
        const float upwardSpeed = (std::max)(0.0f, velocity.y);
        const float apex = playerPosition.y + upwardSpeed * upwardSpeed /
            (-2.0f * rigidbody.GetGravity().y);
        const float remainingHeight = m_climbTargetHeight - apex;
        if (!m_climbComplete && remainingHeight <= 0.0f)
        {
            m_climbComplete = true;
            m_climbFadeRemaining = (std::max)(0.0f, m_climbFadeDuration);
        }
        // Fade in time only after sufficient momentum is available. Fading by
        // height alone can balance gravity below the target and hover forever.
        const float t = !m_climbComplete ? 1.0f : std::clamp(
            (m_climbFadeRemaining - fixedDeltaSeconds * 0.5f) /
            (std::max)(m_climbFadeDuration, 0.001f), 0.0f, 1.0f);
        m_climbFadeRemaining = (std::max)(0.0f, m_climbFadeRemaining - fixedDeltaSeconds);
        const float scale = t * t * (3.0f - 2.0f * t);
        const float y = DirectX::XMVectorGetY(direction);
        if (y > 0.0f) direction = DirectX::XMVectorSetY(direction, y * scale);
        // Deliberately do not normalize: horizontal propulsion stays unchanged.
    }

    const DirectX::XMVECTOR velocityVector =
        DirectX::XMLoadFloat3(&velocity);

    // 現在の速度のうち仮想アンカーへ近づいている速度
    const float pullSpeed =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Dot(
                velocityVector,
                speedLimitDirection));

    // この固定更新で加えたい速度
    float velocityIncrease =
        m_pullAcceleration *
        pullMultiplier *
        pullDeltaSeconds;
    if (m_reconnectBlendRemaining > 0.0f)
    {
        const float t = std::clamp(1.0f - (m_reconnectBlendRemaining - pullDeltaSeconds * 0.5f) /
            (std::max)(m_reconnectBlendDuration, 0.001f), 0.0f, 1.0f);
        velocityIncrease *= t * t * (3.0f - 2.0f * t);
        m_reconnectBlendRemaining = (std::max)(0.0f, m_reconnectBlendRemaining - pullDeltaSeconds);
    }

    // アンカー方向の速度だけを上限に収める
    const float availablePullSpeed =
        m_maximumPullSpeed -
        pullSpeed;

    velocityIncrease =
        std::clamp(
            velocityIncrease,
            0.0f,
            (std::max)(
                availablePullSpeed,
                0.0f));

    if (DirectX::XMVectorGetY(direction) > 0.0f)
        direction = DirectX::XMVectorSetY(direction, DirectX::XMVectorGetY(direction)*m_supportLiftScale);
    m_upwardPullAcceleration = (std::max)(0.0f,
        DirectX::XMVectorGetY(direction) * velocityIncrease / fixedDeltaSeconds);
    if (m_gentleAirConnection && rigidbody.IsUsingGravity())
    {
        // A reconnect never renews a full jump. Assistance softens descent but
        // stays below gravity, and fades as existing upward momentum increases.
        const float rising = std::clamp(velocity.y / 6.0f, 0.0f, 1.0f);
        const float limit = (std::max)(0.0f, -rigidbody.GetGravity().y) *
            (0.70f - 0.40f * rising);
        if (m_upwardPullAcceleration > limit)
        {
            direction = DirectX::XMVectorSetY(direction,
                DirectX::XMVectorGetY(direction) * limit / m_upwardPullAcceleration);
            m_upwardPullAcceleration = limit;
        }
    }

    // 現在の接線方向速度は残しアンカー方向の速度だけを加える
    DirectX::XMStoreFloat3(
        &velocity,
        DirectX::XMVectorAdd(
            velocityVector,
            DirectX::XMVectorScale(
                direction,
                velocityIncrease)));

    rigidbody.SetVelocity(
        velocity);
}
void DualWireActionController::SolveVirtualConstraint(
    Rigidbody& rigidbody,
    Transform& transform,
    float fixedDeltaSeconds) const
{
    if (fixedDeltaSeconds <= 0.0f || UsesSwingArc() || IsSwingLaunchWaiting()) return;
    DirectX::XMFLOAT3 virtualAnchor{};

    if (!TryGetVirtualAnchor(
        virtualAnchor))
    {
        return;
    }

    const DirectX::XMFLOAT3 playerPosition =
        transform.GetPosition();

    const DirectX::XMVECTOR toAnchor =
        DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&virtualAnchor),
            DirectX::XMLoadFloat3(&playerPosition));

    const float distanceSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector3LengthSq(toAnchor));

    constexpr float epsilon =
        0.000001f;

    if (distanceSquared <= epsilon)
    {
        return;
    }

    const float distance =
        DirectX::XMVectorGetX(
            DirectX::XMVectorSqrt(
                DirectX::XMVectorReplicate(distanceSquared)));

    const float virtualWireLength =
        GetVirtualWireLength();

    const float stretch =
        distance -
        virtualWireLength;

    if(UsesContinuousTraversal() && !rigidbody.IsGrounded() &&
        !m_launchPending && !m_launchReady) {
        const auto v=rigidbody.GetVelocity();
        const float nx=DirectX::XMVectorGetX(toAnchor)/distance;
        const float ny=DirectX::XMVectorGetY(toAnchor)/distance;
        const float nz=DirectX::XMVectorGetZ(toAnchor)/distance;
        const float outward=-(v.x*nx+v.y*ny+v.z*nz);
        const float slack=(std::max)(0.f,-stretch);
        // Start braking within stopping distance, before crossing the rope limit.
        // Bound the correction in units/second rather than removing a fraction
        // of a high velocity in a single frame.
        const float allowed=std::sqrt(2.f*60.f*slack);
        const float correction=std::clamp(outward-allowed+(std::max)(0.f,stretch)*4.f,
            0.f,60.f*fixedDeltaSeconds);
        float dy=ny*correction;
        if(dy>0.f) {
            const float budget=(m_descentRequested || m_extending)?0.f:
                (std::max)(0.f,35.f-m_upwardPullAcceleration);
            dy=(std::min)(dy,budget*fixedDeltaSeconds)*m_supportLiftScale;
        }
        rigidbody.SetVelocity(v.x+nx*correction,v.y+dy,v.z+nz*correction);
        // Keep a bounded positional fallback for accumulated stretch, but do
        // not teleport upward: the continuous velocity correction owns lift.
        const float recovery=(std::min)((std::max)(0.f,stretch)*.1f,4.f*fixedDeltaSeconds);
        transform.Translate(nx*recovery,(std::min)(0.f,ny*recovery),nz*recovery);
        return;
    }

    // 仮想ワイヤーがたるんでいれば補正しない
    if (stretch <= 0.0f)
    {
        return;
    }

    const float inverseDistance =
        1.0f /
        distance;

    // 元の「長さの逆数を掛ける」正規化を維持する
    const DirectX::XMVECTOR direction =
        DirectX::XMVectorScale(
            toAnchor,
            inverseDistance);

    // -----------------------------------------
    // 柔らかい位置補正
    // -----------------------------------------

    const auto incoming = rigidbody.GetVelocity();
    const float planarSpeed = std::hypot(incoming.x,incoming.z);
    float relief = 0.f;
    float forwardRelief = 0.f;
    if (m_hasDriveTarget && !rigidbody.IsGrounded() && planarSpeed > 3.f) {
        const float hx = incoming.x/planarSpeed, hz = incoming.z/planarSpeed;
        const float passed = (playerPosition.x-virtualAnchor.x)*hx + (playerPosition.z-virtualAnchor.z)*hz;
        const float alignment = std::clamp((hx*m_controlDirection.x+hz*m_controlDirection.z-.5f)*2.f,0.f,1.f);
        const float t = std::clamp(passed/((std::max)(2.f,planarSpeed*.15f)),0.f,1.f);
        relief = .25f*alignment*t*t*(3.f-2.f*t);
        if (passed > 0.f && m_straightShotStrength > 0.f) {
            // Ease into the full longitudinal constraint as the shot travels past its support.
            const float progress = std::clamp(stretch / (planarSpeed * .3f), 0.f, 1.f);
            forwardRelief = .35f * m_straightShotStrength * alignment *
                (1.f - progress * progress * (3.f - 2.f * progress));
        }
    }
    const auto softenForwardBrake = [&](float& x, float& z) {
        if (forwardRelief <= 0.f) return;
        const float hx = incoming.x / planarSpeed, hz = incoming.z / planarSpeed;
        const float braking = (std::min)(0.f, x * hx + z * hz);
        x -= hx * braking * forwardRelief;
        z -= hz * braking * forwardRelief;
    };
    const float positionCorrection =
        stretch *
        (1.0f - std::pow(1.0f - m_constraintPositionCorrection, fixedDeltaSeconds * 60.0f));

    DirectX::XMFLOAT3 translation{};

    DirectX::XMStoreFloat3(
        &translation,
        DirectX::XMVectorScale(
            direction,
            positionCorrection));
    translation.x *= 1.f-relief;
    translation.z *= 1.f-relief;
    softenForwardBrake(translation.x, translation.z);

    transform.Translate(
        translation.x,
        translation.y > 0.0f ? translation.y * (m_gentleAirConnection ? 0.0f : m_supportLiftScale) : translation.y,
        translation.z);

    // -----------------------------------------
    // アンカーから離れる速度を部分的に残す
    // -----------------------------------------

    DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();

    const DirectX::XMVECTOR velocityVector =
        DirectX::XMLoadFloat3(&velocity);

    const float velocityAlongWire =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Dot(
                velocityVector,
                direction));

    // 負の値はアンカーから離れる速度
    if (velocityAlongWire < 0.0f)
    {
        const float velocityRemoval =
            velocityAlongWire *
            (1.0f -
                std::pow(m_outwardVelocityRetention + relief*(1.f-m_outwardVelocityRetention),
                    fixedDeltaSeconds * 60.0f));

        DirectX::XMStoreFloat3(
            &velocity,
            DirectX::XMVectorSubtract(
                velocityVector,
                DirectX::XMVectorScale(
                    direction,
                    velocityRemoval)));

        float deltaX = velocity.x - incoming.x, deltaZ = velocity.z - incoming.z;
        softenForwardBrake(deltaX, deltaZ);
        velocity.x = incoming.x + deltaX;
        velocity.z = incoming.z + deltaZ;
        // A virtual rope constraint must not bypass the gentle lift budget.
        if (m_gentleAirConnection)
            velocity.y = (std::min)(velocity.y, rigidbody.GetVelocity().y);
        else if (velocity.y > rigidbody.GetVelocity().y)
            velocity.y = rigidbody.GetVelocity().y +
                (velocity.y-rigidbody.GetVelocity().y)*m_supportLiftScale;
        rigidbody.SetVelocity(
            velocity);
    }
}

void DualWireActionController::ApplyLowSpeedAssist(Rigidbody& body, const DirectX::XMFLOAT3& position,
    const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world, ColliderId ignored, float dt, bool blocked)
{
    using namespace DirectX;
    if(dt<=0) return;
    m_lowSpeedCooldown=(std::max)(0.f,m_lowSpeedCooldown-dt);
    const bool attached=IsAnyAttached();
    const auto left=m_leftWire.GetAttachmentRevision(), right=m_rightWire.GetAttachmentRevision();
    const bool fresh=attached && (!m_lowSpeedWasAttached || left!=m_lowSpeedLeftRevision || right!=m_lowSpeedRightRevision);
    m_lowSpeedWasAttached=attached;m_lowSpeedLeftRevision=left;m_lowSpeedRightRevision=right;
    if(!m_lowSpeedAssistEnabled || !attached || blocked || m_combatVisualMode) {
        m_lowSpeedPending=false;m_lowSpeedRemaining=0;return;
    }
    if(fresh && m_lowSpeedCooldown<=0 && m_lowSpeedRemaining<=0) m_lowSpeedPending=true;
    if(IsSwingLaunchWaiting() || m_launchPending || m_launchReady || m_pullDelayRemainingTime>0) return;
    if(m_lowSpeedPending) {
        m_lowSpeedPending=false;m_lowSpeedRemaining=m_lowSpeedDuration;
        // One budget per launch/recovery, never refreshed by rapid reconnects.
        m_lowSpeedCooldown=m_lowSpeedDuration+1.f;
    }
    const float step=(std::min)(dt,m_lowSpeedRemaining);
    m_lowSpeedRemaining=(std::max)(0.f,m_lowSpeedRemaining-dt);
    if(step<=0 || body.IsGrounded() || m_extending || m_descentRequested) return;
    const auto v=XMLoadFloat3(&body.GetVelocity());
    const float speed=XMVectorGetX(XMVector3Length(v));
    if(speed>=m_lowSpeedTarget) {m_lowSpeedRemaining=0;return;}
    auto direction=XMLoadFloat3(&m_controlDirection);
    if(UsesSwingArc()) {
        if(m_pillarShot) return; // Pillar orbit already owns its tangential speed.
        if(!m_swingLoaded) return;
        const auto& wire=m_swingSide==2 ? m_rightWire : m_leftWire;
        auto radial=XMVectorSubtract(XMLoadFloat3(&position),XMLoadFloat3(&wire.GetAnchorPoint()));
        if(XMVectorGetX(XMVector3LengthSq(radial))<.001f)return;
        radial=XMVector3Normalize(radial);
        direction=XMVectorSubtract(v,XMVectorScale(radial,XMVectorGetX(XMVector3Dot(v,radial))));
    }
    if(XMVectorGetX(XMVector3LengthSq(direction))<.001f)return;
    direction=XMVector3Normalize(direction);
    if(XMVectorGetX(XMVector3Dot(v,direction))<0)return;
    const float fade=std::clamp((m_lowSpeedTarget-speed)/(std::max)(1.f,m_lowSpeedTarget*.5f),0.f,1.f);
    auto next=XMVectorAdd(v,XMVectorScale(direction,m_lowSpeedAcceleration*fade*step));
    const float nextSpeed=XMVectorGetX(XMVector3Length(next));
    if(nextSpeed>m_lowSpeedTarget)next=XMVectorScale(next,m_lowSpeedTarget/nextSpeed);
    XMFLOAT3 travel;XMStoreFloat3(&travel,XMVectorScale(next,.15f));
    PhysicsSweepHit hit{};
    if(world.SweepAabb(bounds,travel,hit,ignored,ToCollisionMask(CollisionLayer::World)) && std::abs(hit.collision.normal.y)<.7f) {
        m_lowSpeedRemaining=0;return;
    }
    XMFLOAT3 result;XMStoreFloat3(&result,next);body.SetVelocity(result);
}

void DualWireActionController::ResetPullTime()
{
    m_pullElapsedTime = 0.0f;
    m_wireConnectedTime = 0.0f;
}

float DualWireActionController::CalculatePullMultiplier(float elapsedTime) const
{
    const float start = (std::max)(0.0f, m_pullFadeStartTime);
    const float sustained = std::clamp(m_sustainedPullMultiplier, 0.0f, 1.0f);
    if (elapsedTime <= start) return 1.0f;
    if (m_pullFadeDuration <= 0.0f) return sustained;
    const float fadeT = std::clamp((elapsedTime - start) / m_pullFadeDuration, 0.0f, 1.0f);
    return 1.0f + (sustained - 1.0f) * fadeT;
}

float DualWireActionController::GetCurrentPullMultiplier() const
{
    if (!IsAnyAttached() || m_pullDelayRemainingTime > 0.0f) return 0.0f;
    return CalculatePullMultiplier(m_pullElapsedTime);
}

float DualWireActionController::GetCurrentEffectivePullAcceleration() const
{
    // MaximumPullSpeedによる制限を適用する前の要求加速度。
    return m_pullAcceleration * GetCurrentPullMultiplier();
}

void DualWireActionController::Detach()
{
    m_pendingSwingJump.reset();
    m_airShotBufferRemaining = 0.f;
    m_groundContactTime = m_groundConnectionGap = 0;
    ResetPullTime();
    DetachWires();
    m_reconnectPending = false;
    if (m_lowRecoveryRemaining > 0.0f) m_relaunchLatched = false;
    m_lowRecoveryRemaining = 0.0f;
}

void DualWireActionController::DetachWires()
{
    m_normalTargets = {};
    CancelBridgeJump();
    m_climbShot = 0.f;
    m_climbShotPending = false;
    m_attachedTurnStick = m_attachedTurnElapsed = 0.f;
    m_highDiveCredit=m_bridgeCatchDescent=0.f;
    m_turnActive=false; m_turnHold=m_turnWeight=0.f; m_turnSide=0.f;
    m_skillDescent=m_skillDrop=m_skillGrace=m_skillPending=m_skillRemaining=m_skillWeight=0.f;
    m_swingSide=0; m_swingAge=0; m_swingDistance=m_swingTension=0;
    m_reconnectPending = IsAnyAttached();
    m_hasDriveTarget = false;
    m_upwardPullAcceleration = 0.0f;
    m_anchorBehindTime = 0.0f;
    m_virtualReel.Clear();
    // Preserve the pull envelope and climb budget through automatic reconnects.
    m_wireConnectedTime = 0.0f;
    m_leftWire.Detach();
    m_rightWire.Detach();

    m_launchDelayRemainingTime =
        0.0f;

    m_launchPending =
        false;

    m_launchReady =
        false;

    m_pullDelayRemainingTime =
        0.0f;
}

bool DualWireActionController::IsAnyAttached() const
{
    return
        m_leftWire.IsAttached() ||
        m_rightWire.IsAttached();
}

bool DualWireActionController::IsBothAttached() const
{
    return
        m_leftWire.IsAttached() &&
        m_rightWire.IsAttached();
}

bool DualWireActionController::ConsumeAttachmentStarted()
{
    // 短絡評価を使うと右側の通知が消費されない可能性があるため、別々に呼ぶ
    const bool leftStarted =
        m_leftWire.
        ConsumeAttachmentStarted();

    const bool rightStarted =
        m_rightWire.
        ConsumeAttachmentStarted();

    return
        leftStarted ||
        rightStarted;
}

WireLaunchEvent DualWireActionController::ConsumeLaunchEvent(bool grounded)
{
    if (!m_launchReady) return WireLaunchEvent::None;
    const bool groundTakeoff = grounded && IsSwingLaunchWaiting();
    m_launchReady = false;
    m_launchAssistUsed = true;
    return groundTakeoff ? WireLaunchEvent::GroundTakeoff : WireLaunchEvent::Assist;
}

void DualWireActionController::ResetLaunchAssist()
{
    CancelBridgeJump();
    m_climbShot = 0.f;
    m_climbShotPending = false;
    m_skillUsed=m_skillHasRisen=false;m_skillLow=m_skillPeak=m_skillCooldown=0.f;
    m_skillDescent=m_skillDrop=m_skillGrace=m_skillPending=m_skillRemaining=m_skillWeight=0.f;
    m_normalArcAge=m_normalArcPending=-1.f;
    m_pendingSwingJump.reset();
    m_swingJump = {};
    m_normalArcUsed=m_normalArcAttached=false;
    m_normalArcPeak=m_normalArcCooldown=0.f;
    m_lowSpeedPending=m_lowSpeedWasAttached=false;
    m_lowSpeedRemaining=m_lowSpeedCooldown=0;
    m_launchAssistUsed =
        false;
}

bool DualWireActionController::TryGetVirtualAnchor(
    DirectX::XMFLOAT3& virtualAnchor) const
{
    if (m_combatVisualMode) return false;
    if (m_turnActive && IsAnyAttached()) {
        virtualAnchor=m_swingAnchor;
        return true;
    }
    if (m_hasDriveTarget && IsAnyAttached())
    {
        virtualAnchor = m_driveTarget;
        return true;
    }

    return TryGetPhysicalAnchorCenter(virtualAnchor);
}

bool DualWireActionController::TryGetPhysicalAnchorCenter(
    DirectX::XMFLOAT3& virtualAnchor) const
{
    const bool leftAttached =
        m_leftWire.IsAttached();

    const bool rightAttached =
        m_rightWire.IsAttached();

    if (!leftAttached &&
        !rightAttached)
    {
        virtualAnchor =
        {
            0.0f,
            0.0f,
            0.0f
        };

        return false;
    }

    if (leftAttached &&
        rightAttached)
    {
        const DirectX::XMFLOAT3& leftAnchor =
            m_leftWire.GetAnchorPoint();

        const DirectX::XMFLOAT3& rightAnchor =
            m_rightWire.GetAnchorPoint();

        DirectX::XMStoreFloat3(
            &virtualAnchor,
            DirectX::XMVectorScale(
                DirectX::XMVectorAdd(
                    DirectX::XMLoadFloat3(&leftAnchor),
                    DirectX::XMLoadFloat3(&rightAnchor)),
                0.5f));

        return true;
    }

    if (leftAttached)
    {
        virtualAnchor =
            m_leftWire.GetAnchorPoint();

        return true;
    }

    virtualAnchor =
        m_rightWire.GetAnchorPoint();

    return true;
}

float DualWireActionController::GetVirtualWireLength() const
{
    return
        IsAnyAttached() ? m_virtualReel.length : 0.0f;
}

WireActionController&
DualWireActionController::GetLeftWire()
{
    return m_leftWire;
}

const WireActionController&
DualWireActionController::GetLeftWire() const
{
    return m_leftWire;
}

WireActionController&
DualWireActionController::GetRightWire()
{
    return m_rightWire;
}

const WireActionController&
DualWireActionController::GetRightWire() const
{
    return m_rightWire;
}

void DualWireActionController::SetLeftFireKey(
    int keyCode)
{
    m_leftWire.SetFireKey(
        keyCode);
}

void DualWireActionController::SetRightFireKey(
    int keyCode)
{
    m_rightWire.SetFireKey(
        keyCode);
}

void DualWireActionController::SetAutoAimSpread(
    float spread)
{
    m_leftWire.SetAutoAimSpread(
        spread);

    m_rightWire.SetAutoAimSpread(
        spread);
}

void DualWireActionController::SetAimSeparation(
    float separation)
{
    const float safeSeparation =
        (std::max)(
            separation,
            0.0f);

    m_leftWire.SetAutoAimHorizontalBias(
        -safeSeparation);

    m_rightWire.SetAutoAimHorizontalBias(
        safeSeparation);
}

void DualWireActionController::SetMinimumPhysicalAnchorSeparation(float separation)
{
    m_minimumPhysicalAnchorSeparation = (std::max)(separation, 0.0f);
}

void DualWireActionController::SetMaximumDistance(
    float maximumDistance)
{
    if (maximumDistance > 0.0f) m_maximumWireDistance = maximumDistance;

    m_leftWire.SetMaximumDistance(
        maximumDistance);

    m_rightWire.SetMaximumDistance(
        maximumDistance);
}

void DualWireActionController::SetMinimumWireLength(
    float minimumWireLength)
{
    if (minimumWireLength > 0.0f) m_virtualReel.minimumLength = minimumWireLength;

    m_leftWire.SetMinimumWireLength(
        minimumWireLength);

    m_rightWire.SetMinimumWireLength(
        minimumWireLength);
}

void DualWireActionController::SetReelSpeed(
    float reelSpeed)
{
    if (reelSpeed >= 0.0f) m_virtualReel.reelSpeed = reelSpeed;

    m_leftWire.SetReelSpeed(
        reelSpeed);

    m_rightWire.SetReelSpeed(
        reelSpeed);
}

void DualWireActionController::SetExtendSpeed(
    float extendSpeed)
{
    if (extendSpeed >= 0.0f) m_virtualReel.extendSpeed = extendSpeed;

    m_leftWire.SetExtendSpeed(
        extendSpeed);

    m_rightWire.SetExtendSpeed(
        extendSpeed);
}

void DualWireActionController::SetSpringStrength(
    float springStrength)
{
    m_leftWire.SetSpringStrength(
        springStrength);

    m_rightWire.SetSpringStrength(
        springStrength);
}

void DualWireActionController::SetDamping(
    float damping)
{
    m_leftWire.SetDamping(
        damping);

    m_rightWire.SetDamping(
        damping);
}

void DualWireActionController::SetAutomaticReelSpeed(
    float speed)
{
    if (speed >= 0.0f) m_virtualReel.automaticSpeed = speed;

    m_leftWire.SetAutomaticReelSpeed(
        speed);

    m_rightWire.SetAutomaticReelSpeed(
        speed);
}

void DualWireActionController::SetAutomaticReelDuration(
    float duration)
{
    if (duration >= 0.0f) m_virtualReel.automaticDuration = duration;

    m_leftWire.SetAutomaticReelDuration(
        duration);

    m_rightWire.SetAutomaticReelDuration(
        duration);
}

void DualWireActionController::SetAutomaticReelDelay(
    float delay)
{
    if (delay >= 0.0f) m_virtualReel.automaticDelay = delay;

    m_leftWire.SetAutomaticReelDelay(
        delay);

    m_rightWire.SetAutomaticReelDelay(
        delay);
}

void DualWireActionController::SetLaunchDelay(
    float delay)
{
    if (delay >= 0.0f)
    {
        m_launchDelay =
            delay;
    }
}

void DualWireActionController::SetPullAcceleration(
    float acceleration)
{
    if (acceleration >= 0.0f)
    {
        m_pullAcceleration =
            acceleration;
    }
}

void DualWireActionController::SetPullDelay(
    float delay)
{
    if (delay >= 0.0f)
    {
        m_pullDelay =
            delay;
    }
}

void DualWireActionController::SetMaximumPullSpeed(
    float maximumSpeed)
{
    if (maximumSpeed >= 0.0f)
    {
        m_maximumPullSpeed =
            maximumSpeed;
    }
}

void DualWireActionController::SetConstraintPositionCorrection(
    float correction)
{
    m_constraintPositionCorrection =
        std::clamp(
            correction,
            0.0f,
            1.0f);
}

void DualWireActionController::SetOutwardVelocityRetention(
    float retention)
{
    m_outwardVelocityRetention =
        std::clamp(
            retention,
            0.0f,
            1.0f);
}

void DualWireActionController::UpdateVirtualLength(
    const DirectX::XMFLOAT3& playerPosition, bool begin)
{
    DirectX::XMFLOAT3 anchor{};
    if (!TryGetVirtualAnchor(anchor)) return;
    const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
        DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&anchor), DirectX::XMLoadFloat3(&playerPosition))));
    // 構成変更で瞬間的な位置補正を起こさない。片側追加ではAuto Reelを再開しない。
    if (begin) m_virtualReel.Begin(distance);
    else m_virtualReel.length = distance;
}

void DualWireActionController::SetMinimumAttachmentDistance(
    float minimumDistance)
{
    m_leftWire.
        SetMinimumAttachmentDistance(
            minimumDistance);

    m_rightWire.
        SetMinimumAttachmentDistance(
            minimumDistance);
}

void DualWireActionController::SetAutomaticReattachDelay(
    float delay)
{
    m_leftWire.
        SetAutomaticReattachDelay(
            delay);

    m_rightWire.
        SetAutomaticReattachDelay(
            delay);
}

void DualWireActionController::SetSameAnchorCooldown(
    float duration)
{
    m_leftWire.SetSameAnchorCooldown(
        duration);

    m_rightWire.SetSameAnchorCooldown(
        duration);
}

void DualWireActionController::SetCombatVisualMode(bool enabled)
{
    if(enabled==m_combatVisualMode)return;
    Detach(); ResetGroundRelaunch(); m_combatVisualMode=enabled; m_combatRefreshSpacing=0;
}
void DualWireActionController::UpdateCombatVisuals(const PhysicsWorld& world,
    const DirectX::XMFLOAT3& player, const DirectX::XMFLOAT3& heading,
    bool held, float dt, ColliderId ignored)
{
    m_combatRefreshSpacing=(std::max)(0.f,m_combatRefreshSpacing-dt);
    if(m_rightWire.IsAttached())m_leftWire.SetPairedAnchorConstraint(true,m_rightWire.GetAnchorPoint(),m_minimumPhysicalAnchorSeparation);
    const bool changed=m_leftWire.UpdateCombatVisual(world,player,heading,-1,held,dt,
        m_combatReconnectInterval,m_combatRefreshSpacing<=0,ignored);
    m_leftWire.SetPairedAnchorConstraint(false);
    if(changed)m_combatRefreshSpacing=.45f;
    if(m_leftWire.IsAttached())m_rightWire.SetPairedAnchorConstraint(true,m_leftWire.GetAnchorPoint(),m_minimumPhysicalAnchorSeparation);
    if(m_rightWire.UpdateCombatVisual(world,player,heading,1,held,dt,
        m_combatReconnectInterval+.45f,m_combatRefreshSpacing<=0,ignored))m_combatRefreshSpacing=.45f;
    m_rightWire.SetPairedAnchorConstraint(false);
}

// Use the column axis for the horizontal arc; the visible ends remain on its surface.
bool DualWireActionController::UpdateInputOrbit(Rigidbody& body, const Transform& transform, float dt,
    const WireTurnClearance* clearance)
{
    if(dt<=0.f || m_launchPending || m_launchReady) return false;
    if(body.IsGrounded()) {
        if(m_turnActive) {m_turnActive=false;m_swingLoaded=false;m_swingSide=0;}
        m_attachedTurnStick = m_attachedTurnElapsed = 0.f;
        m_turnHold=0.f;
        return false;
    }
    const auto p=transform.GetPosition();
    auto v=body.GetVelocity();
    const float speed=std::hypot(v.x,v.z);
    if(!m_turnActive) {
        const bool attachedStickTurn = m_attachedTurnStick != 0.f;
        if (attachedStickTurn) {
            m_attachedTurnElapsed += dt;
            if (m_attachedTurnElapsed + .000001f < m_attachedTurnHoldSeconds) return false;
        }
        const float turnInput = attachedStickTurn ? m_attachedTurnStick : m_turnInput;
        // A completed gesture gets one opportunity; it cannot silently catch
        // a different support later if the current one is unusable.
        m_attachedTurnStick = m_attachedTurnElapsed = 0.f;
        if(std::abs(turnInput)<.55f || speed<4.f) { m_turnHold=0.f; return false; }
        const float side=turnInput>0.f?1.f:-1.f;
        if(side!=m_turnSide) {m_turnHold=0.f;m_turnSide=side;}
        m_turnHold+=dt;
        if(!m_padOrbitControls && m_turnHold<.16f) return false;
        auto& support=side>0?m_rightWire:m_leftWire;
        auto& other=side>0?m_leftWire:m_rightWire;
        if(!support.IsAttached() || (m_padOrbitControls && !attachedStickTurn &&
            (!m_turnPreview || support.GetAnchorColliderId()!=m_previewSupport))) return false;
        const auto a=support.GetAnchorPoint();
        const float dx=a.x-p.x,dz=a.z-p.z;
        const float radius=std::hypot(dx,dz);
        if (!CanEnterInputOrbit(p, v, a, side)) return false;
        if (attachedStickTurn) m_padOrbitIntent = std::abs(turnInput);
        m_turnActive=true;
        m_turnRadius=radius;
        m_turnLength=std::hypot(radius,a.y-p.y);
        m_turnWeight=0.f;
        m_turnPivotStart={p.x+side*v.z/speed*radius,a.y,p.z-side*v.x/speed*radius};
        m_swingSide=side>0?2:1;
        m_swingEntryHeading={v.x/speed,0,v.z/speed};
        m_swingLoaded=true;
        m_diveShot=false; m_diveCaught=false;
        // Keep both if they support the same turn. Otherwise retire only the
        // opposing wire, without moving the remaining attachment or relaunching.
        if(other.IsAttached()) {
            const auto b=other.GetAnchorPoint();
            const float separation=std::sqrt((b.x-a.x)*(b.x-a.x)+(b.y-a.y)*(b.y-a.y)+(b.z-a.z)*(b.z-a.z));
            if(other.GetAnchorColliderId()!=support.GetAnchorColliderId() || separation>2.f) other.Detach();
        }
        m_upwardPullAcceleration=0.f;
    }
    auto& support=m_swingSide==2?m_rightWire:m_leftWire;
    if(!support.IsAttached()) { DetachWires(); return true; }
    const auto anchor=support.GetAnchorPoint();
    m_turnWeight=(std::min)(1.f,m_turnWeight+dt/.45f);
    const float blend=m_turnWeight*m_turnWeight*(3.f-2.f*m_turnWeight);
    const DirectX::XMFLOAT3 pivot{m_turnPivotStart.x+(anchor.x-m_turnPivotStart.x)*blend,
        anchor.y,m_turnPivotStart.z+(anchor.z-m_turnPivotStart.z)*blend};
    const float dx=p.x-pivot.x,dz=p.z-pivot.z;
    const float radius=std::hypot(dx,dz);
    if(radius<2.f || speed<.1f) { DetachWires(); return true; }
    const float nx=dx/radius,nz=dz/radius;
    if (m_padOrbitControls && m_turnInput*m_turnSide > .1f)
        m_padOrbitIntent = std::clamp(m_turnInput*m_turnSide,0.f,1.f);
    const float intent=m_padOrbitControls ? m_padOrbitIntent : std::clamp(m_turnInput*m_turnSide,0.f,1.f);
    // Neutral/counter-steering shallows the turn, never reverses around a support
    // on the wrong side. No direct position correction or added horizontal speed.
    const float goalRadius=m_turnRadius*(1.f+(1.f-intent)*.5f);
    const float radial=v.x*nx+v.z*nz;
    const auto pull = [&](float r, float outward, float scale) {
        const float wanted = (std::max)(2.f, goalRadius / scale);
        return std::clamp(speed*speed/(std::max)(wanted,8.f)+(r-wanted)*2.f+outward*2.f,0.f,65.f)*blend;
    };
    float scale = 1.f;
    if (clearance && speed > 4.f)
    {
        const WireTurnClearance::Tether tether{p,anchor,support.GetAnchorColliderId()};
        scale = clearance->SelectScale([&](float candidate) {
            WireTurnClearance::Path path{};
            const float step = (std::min)(.55f, 22.f / speed) / path.size();
            float x = dx, z = dz, vx = v.x, vz = v.z;
            for (size_t i = 0; i < path.size(); ++i)
            {
                const float r = (std::max)(.01f, std::hypot(x,z));
                const float force = pull(r, (vx*x+vz*z)/r, candidate);
                vx -= x/r*force*step;
                vz -= z/r*force*step;
                const float normalize = speed / (std::max)(.01f, std::hypot(vx,vz));
                vx *= normalize; vz *= normalize;
                x += vx*step; z += vz*step;
                path[i] = {x-dx, v.y*step*(i+1), z-dz};
            }
            return path;
        }, &tether);
    }
    const float acceleration=pull(radius,radial,scale);
    m_swingTension=acceleration;
    const float vx=v.x-nx*acceleration*dt,vz=v.z-nz*acceleration*dt;
    const float nextSpeed=std::hypot(vx,vz);
    if(nextSpeed>.001f) {
        const float x=vx*speed/nextSpeed,z=vz*speed/nextSpeed;
        // A taut line also supports the vertical arc; it must not become a
        // horizontal orbit with an indefinitely stretching visual wire.
        const float height=anchor.y-p.y;
        const float length=std::hypot(radius,height);
        const float outward=(radial*radius-v.y*height)/(std::max)(length,.01f);
        const float taut=std::clamp((length/m_turnLength-.95f)/.05f,0.f,1.f);
        const float tension=std::clamp((speed*speed+v.y*v.y)/m_turnLength+
            (length-m_turnLength)*4.f+outward*2.f,0.f,65.f)*taut*blend;
        // W/S remains an explicit vertical adjustment. Gravity still acts.
        const float vertical=std::clamp(m_pillarVerticalInput,-1.f,1.f)*10.f;
        body.SetVelocity(x,v.y+(vertical+tension*height/(std::max)(length,.01f))*dt,z);
        m_pillarTurnRate=0.f; // Compare with the existing velocity-follow camera.
    }
    m_swingAnchor=pivot;m_swingDistance=radius;m_swingLength=m_turnLength;
    m_swingAge+=dt;
    m_swingDecision="左右入力の旋回";
    m_swingReleaseReason="離すと現在の進行方向へ離脱";
    return true;
}

void DualWireActionController::UpdatePillarOrbit(Rigidbody& body, const Transform& transform, float dt,
    const WireTurnClearance* clearance)
{
    const auto p=transform.GetPosition();
    const auto v=body.GetVelocity();
    const float dx=p.x-m_pillarCenter.x, dz=p.z-m_pillarCenter.z;
    const float radius=std::hypot(dx,dz);
    const float speed=std::hypot(v.x,v.z);
    m_swingDistance=radius;
    if (radius<.01f) { DetachWires(); return; }
    const float nx=dx/radius, nz=dz/radius;
    if (m_pillarRadius==0) {
        // While approaching the support, keep the entry velocity until the rope catches.
        const float inward=-(v.x*nx+v.z*nz);
        if (inward>speed*.20f && radius>m_pillarClearance+speed*.28f) return;
        m_pillarRadius=(std::max)(radius,m_pillarClearance);
        m_pillarSpeed=(std::max)(10.f,speed);
        m_pillarSide=(v.x*nz-v.z*nx)>=0 ? 1.f : -1.f;
        m_orbitHeight=p.y;
        m_swingEntryHeading=m_controlDirection;
        m_swingSide=m_leftWire.IsAttached()?1:2;
        m_swingLoaded=true;
    }
    const float startAngle = std::atan2(nx,nz);
    const auto orbitRadius = [&](float factor) {
        return (std::max)(m_pillarClearance, m_pillarRadius +
            (factor-1.f)*(std::min)(4.f,.35f*m_pillarRadius));
    };
    float scale = 1.f;
    if (clearance)
    {
        const auto& support = m_swingSide == 2 ? m_rightWire : m_leftWire;
        const WireTurnClearance::Tether tether{p,support.GetAnchorPoint(),support.GetAnchorColliderId()};
        scale = clearance->SelectScale([&](float candidate) {
            WireTurnClearance::Path path{};
            const float step = (std::min)(.55f,22.f/m_pillarSpeed) / path.size();
            float angle = startAngle, r = radius;
            for (size_t i = 0; i < path.size(); ++i)
            {
                r += (orbitRadius(candidate)-r)*(-std::expm1(-4.f*step));
                angle += m_pillarSide*m_pillarSpeed/(std::max)(.1f,r)*step;
                path[i] = {std::sin(angle)*r-dx,v.y*step*(i+1),std::cos(angle)*r-dz};
            }
            return path;
        }, &tether);
    }
    const float goalRadius = orbitRadius(scale);
    m_pillarTurnRate=m_pillarSide*m_pillarSpeed/(scale == 1.f ? m_pillarRadius : (std::max)(.1f,radius));
    m_swingAge+=dt;
    m_swingLength=m_pillarRadius;
    m_swingDecision="柱の旋回（緩やかな上昇）";
    m_swingReleaseReason="ボタンを離すと接線方向へ離脱";
    const float nextAngle=startAngle+m_pillarTurnRate*dt;
    const float nextRadius=radius+(goalRadius-radius)*(1.f-std::exp(-4.f*dt));
    const float nextX=m_pillarCenter.x+std::sin(nextAngle)*nextRadius;
    const float nextZ=m_pillarCenter.z+std::cos(nextAngle)*nextRadius;
    // Rise per angular distance, not per elapsed second. Stop building a height
    // target if blocked, and taper below the actual attachment point.
    const float anchorY=(m_swingSide==2 ? m_rightWire : m_leftWire).GetAnchorPoint().y;
    const float ceiling=anchorY-1.f;
    const float fade=std::clamp((ceiling-(std::max)(p.y,m_orbitHeight))/4.f,0.f,1.f);
    const float baseRise=std::abs(m_pillarTurnRate)*m_pillarRisePerTurn/DirectX::XM_2PI;
    const float verticalFactor=m_pillarVerticalInput<0.f ? m_pillarVerticalInput : 1.f+m_pillarVerticalInput;
    const float riseSpeed=std::clamp(baseRise*verticalFactor,-m_pillarRiseMaxSpeed,m_pillarRiseMaxSpeed)*
        (verticalFactor>0.f ? fade : 1.f);
    m_orbitHeight=std::clamp(m_orbitHeight,p.y-2.f,p.y+2.f);
    m_orbitHeight+=riseSpeed*dt;
    const float vy=v.y+std::clamp((m_orbitHeight-p.y)*8.f-v.y*5.f,-35.f,35.f)*dt;
    body.SetVelocity((nextX-p.x)/dt,vy-(body.IsUsingGravity()?body.GetGravity().y*dt:0.f),(nextZ-p.z)/dt);
}

bool DualWireActionController::CatchBridgeSwing(DirectX::XMFLOAT3& velocity, const DirectX::XMFLOAT3& position,
                                                const DirectX::XMFLOAT3& anchor, float distance, float dt)
{
    auto& pass = m_bridgePass;
    if (pass.catchFinished) return false;
    const float travel = pass.Travel(position);
    const float forward = velocity.x * pass.heading.x + velocity.z * pass.heading.z;
    const float planar = std::hypot(velocity.x, velocity.z);
    if (travel > pass.exit + std::clamp(planar * .6f, 10.f, 30.f)) {
        pass.catchFinished = true;
        return false;
    }
    if (forward < 2.f || distance >= m_maximumWireDistance) return false;

    const float drop = anchor.y - position.y;
    const float descent = (std::max)(0.f, -velocity.y);
    const float catchTime = std::lerp(.23f, .055f, std::clamp(descent / 22.f, 0.f, 1.f));
    const float t = std::clamp(m_swingAge / catchTime, 0.f, 1.f);
    const float engagement = t * t * (3.f - 2.f * t);
    if (!m_swingLoaded) {
        if (distance < m_swingLength)
            m_swingLength = (std::max)(distance, m_swingLength - (planar + descent) * engagement * dt);
        if (drop < .5f || m_swingLength - distance > 1.f) return false;
    }

    // The fixed mount is usually on the front lip. Pay out line across the span
    // so the bottom is under the deck and the exit tangent still points forward.
    const float middle = .5f * (pass.entry + pass.exit);
    const float radius = std::clamp(planar * .72f, 18.f, 40.f);
    float targetPitch = std::clamp((travel - middle) / radius, -.55f, .60f);
    const float depth = std::clamp((pass.exit - pass.entry) * .8f, 8.f, 15.f);
    const float low = std::clamp((drop + descent * .22f - depth) / 6.f, 0.f, 1.f);
    if (targetPitch < 0.f) targetPitch *= 1.f - .94f * low;
    const float pitch = std::atan2(velocity.y, planar);
    const float speed = std::hypot(velocity.y, planar);
    // Tension can turn a descent upwards only while the mount is overhead.
    // Rotate existing speed into the tangent, keeping the player's lateral steering.
    const float turnRate = 1.4f * forward / radius + 2.8f * low;
    const float turn = drop > 0.f ? std::clamp(targetPitch - pitch, 0.f, turnRate * engagement * dt) : 0.f;
    if (turn <= 0.f && !m_swingLoaded) return false;
    m_swingLoaded = true;
    m_swingLength = distance;
    m_swingTension = speed * turn / dt;
    const float planarScale = speed * std::cos(pitch + turn) / planar;
    velocity = {velocity.x * planarScale, speed * std::sin(pitch + turn), velocity.z * planarScale};
    return true;
}

void DualWireActionController::UpdateSwing(Rigidbody& body, Transform& transform, float dt)
{
    using namespace DirectX;
    const auto position=transform.GetPosition();
    auto* wire=m_swingSide==2 ? &m_rightWire : &m_leftWire;
    // Re-evaluate only at a new connection or when the current support is lost.
    const bool keep=m_swingSide!=0 && wire->IsAttached() && m_swingRevision==wire->GetAttachmentRevision();
    if(!keep) {
        m_swingScores[0]=m_leftWire.IsAttached()?ScoreSwingAnchor(m_leftWire.GetAnchorPoint(),position,body.GetVelocity(),m_controlDirection):-1000.f;
        m_swingScores[1]=m_rightWire.IsAttached()?ScoreSwingAnchor(m_rightWire.GetAnchorPoint(),position,body.GetVelocity(),m_controlDirection):-1000.f;
        wire=m_swingScores[1]>m_swingScores[0]?&m_rightWire:&m_leftWire;
        if(!wire->IsAttached()){m_swingSide=0;m_swingDecision="有効な接続候補なし";return;}
        m_swingDecision=m_leftWire.IsAttached() && m_rightWire.IsAttached() ? "方向・高さ・速度保持の合計点で選択" : "接続できた片側を選択";
        m_swingReleaseConfirm=0;
    }
    auto anchor=wire->GetAnchorPoint();
    if (m_leftWire.IsAttached() && m_rightWire.IsAttached() &&
        m_leftWire.GetAnchorColliderId() != InvalidColliderId &&
        m_leftWire.GetAnchorColliderId() == m_rightWire.GetAnchorColliderId())
        TryGetPhysicalAnchorCenter(anchor);
    auto radial=XMVectorSubtract(XMLoadFloat3(&position),XMLoadFloat3(&anchor));
    float distance=XMVectorGetX(XMVector3Length(radial));
    m_swingDistance=distance; m_swingTension=0;
    if(distance<.01f){m_swingSide=0;return;}
    int side=wire==&m_leftWire?1:2;
    const auto change=XMVectorSubtract(XMLoadFloat3(&anchor),XMLoadFloat3(&m_swingAnchor));
    if(m_swingSide!=side || m_swingRevision!=wire->GetAttachmentRevision() || XMVectorGetX(XMVector3LengthSq(change))>.01f){
        m_swingSide=side;m_swingRevision=wire->GetAttachmentRevision();m_swingAnchor=anchor;m_swingAge=0;
        m_swingLowestHeight=position.y;m_swingHasRisen=false;
        m_highDiveCredit=0.f;m_bridgeCatchDescent=(std::max)(0.f,-body.GetVelocity().y);
        m_swingLoaded=false; m_swingDescended=false;
        m_swingLength=(std::max)(2.f,distance*m_swingLengthScale);
        const auto initial=body.GetVelocity();const float planar=std::hypot(initial.x,initial.z);
        m_swingEntryHeading=planar>1.f?XMFLOAT3{initial.x/planar,0,initial.z/planar}:m_controlDirection;
    }
    m_swingAge+=dt;
    const auto motion=body.GetVelocity();
    if(!m_swingLoaded)m_bridgeCatchDescent=(std::max)(m_bridgeCatchDescent,(std::max)(0.f,-motion.y));
    if (motion.y < -1.f) m_swingDescended = true;
    const float pastSupport=(position.x-anchor.x)*m_swingEntryHeading.x+
        (position.z-anchor.z)*m_swingEntryHeading.z;
    m_swingLowestHeight=(std::min)(m_swingLowestHeight,position.y);
    const float rise=position.y-m_swingLowestHeight;
    if(rise>=6.f && motion.y>3.f)m_swingHasRisen=true;
    // Holding the fire button now keeps the arc. Optional auto exit waits for
    // an actual rise and crest, rather than cutting at the start of the ascent.
    const bool mature=m_swingAge>=m_swingHoldTime;
    const bool crest=mature && m_swingHasRisen && rise>=6.f && motion.y<=2.f && pastSupport>4.f;
    const bool nearSupport=distance<2.f;
    m_swingReleaseReason=!m_swingAutoExit?"手動保持：射出を離すまでスイング":
        !mature?"最小保持時間内":!m_swingHasRisen?"十分な振り上がりを待機":"振り上がりの頂点を待機";
    m_swingReleaseConfirm=m_swingAutoExit && (crest || nearSupport) ? m_swingReleaseConfirm+dt : 0.f;
    if(m_swingReleaseConfirm>=.15f) {
        DetachWires();m_swingReleaseReason=nearSupport?"支点への接近で安全解除":"十分に振り上がった頂点で離脱";return;
    }
    if (!m_extending && !m_reeling && distance < m_swingLength)
        m_swingLength = (std::max)(distance, m_swingLength - GetSwingSlackTakeup() * dt);
    // Q/E reel controls retain their existing bindings.
    m_swingLength=std::clamp(m_swingLength+(m_extending?8.f*dt:0)-(m_reeling?8.f*dt:0),2.f,m_maximumWireDistance);
    auto n=XMVectorScale(radial,1.f/distance);
    auto velocity=XMLoadFloat3(&body.GetVelocity());
    XMFLOAT3 normal;XMStoreFloat3(&normal,n);
    const auto steered=SteerSwing(body.GetVelocity(),normal,m_controlDirection,XMConvertToRadians(m_swingSteering)*m_swingSteeringInput*dt);
    velocity=XMLoadFloat3(&steered);
    // Optional speed assistance is independent from steering and never clamps existing speed down.
    const float speed=XMVectorGetX(XMVector3Length(velocity));
    if(m_swingAcceleration>0 && speed<m_swingAssistSpeed) {
        auto tangentDirection=XMVectorSubtract(XMLoadFloat3(&m_controlDirection),
            XMVectorScale(n,XMVectorGetX(XMVector3Dot(XMLoadFloat3(&m_controlDirection),n))));
        if(XMVectorGetX(XMVector3LengthSq(tangentDirection))>.0001f)
            velocity=XMVectorAdd(velocity,XMVectorScale(XMVector3Normalize(tangentDirection),
                (std::min)(m_swingAcceleration*dt,m_swingAssistSpeed-speed)));
    }
    // Pump along existing tangential motion, only beneath a taut support.
    // Fade out on ascent: never create a continuous upward motor at the crest.
    auto arcTangent=XMVectorSubtract(velocity,XMVectorScale(n,XMVectorGetX(XMVector3Dot(velocity,n))));
    const float arcSpeed=XMVectorGetX(XMVector3Length(arcTangent));
    const float ascentFade=std::clamp(1.f-(std::max)(0.f,XMVectorGetY(velocity))/(6.f+4.f*m_skillWeight),0.f,1.f);
    const float tautFade=std::clamp(1.f-(std::max)(0.f,m_swingLength-distance)/8.f,0.f,1.f);
    const float belowFade=std::clamp(-XMVectorGetY(n)*2.f,0.f,1.f);
    const float totalSpeed=XMVectorGetX(XMVector3Length(velocity));
    if(!body.IsGrounded() && arcSpeed>1.f && totalSpeed<m_swingArcSpeed) {
        const float delta=(std::min)(m_swingArcAcceleration*(1.f+m_skillWeight)*ascentFade*tautFade*belowFade*dt,
            m_swingArcSpeed-totalSpeed);
        if(delta>0.f && m_skillWeight>0.f)BeginSkillTurn();
        velocity=XMVectorAdd(velocity,XMVectorScale(arcTangent,delta/arcSpeed));
    }
    auto gravity=XMLoadFloat3(&body.GetGravity());
    if(body.IsUsingGravity() && !body.IsGrounded())
        velocity=XMVectorAdd(velocity,XMVectorScale(gravity,(m_swingGravityScale-1.f)*dt));
    // Predict the next step including normal gravity; taper tension on a new attachment.
    auto predicted=velocity;
    if(body.IsUsingGravity() && !body.IsGrounded())predicted=XMVectorAdd(predicted,XMVectorScale(gravity,dt));
    if (m_bridgeCourseActive && IsBridgeSwing() && m_swingDescended && !body.IsGrounded() && !m_extending && !m_reeling) {
        XMFLOAT3 caught;
        XMStoreFloat3(&caught, predicted);
        if (CatchBridgeSwing(caught, position, anchor, distance, dt)) {
            if (caught.y > 0.f) m_highDiveCredit = (std::max)(m_highDiveCredit, HighDiveWeight(m_bridgeCatchDescent));
            // The rigidbody will integrate normal gravity after this step.
            if (body.IsUsingGravity())
                XMStoreFloat3(&caught, XMVectorSubtract(XMLoadFloat3(&caught), XMVectorScale(gravity,dt)));
            body.SetVelocity(caught);
            return;
        }
    }
    float outward=XMVectorGetX(XMVector3Dot(predicted,n));
    // Recover stretch over time instead of demanding a one-frame position correction.
    float slack=m_swingLength-distance;
    // Begin braking within stopping distance, before a slack rope becomes taut.
    float allowed=slack>=0 ? (std::min)(slack/dt,std::sqrt(2.f*120.f*slack)) : (std::max)(-8.f,slack*8.f);
    // Account for tangential travel: even zero radial speed increases radius next step.
    auto tangent=XMVectorSubtract(predicted,XMVectorScale(n,outward));
    float curve=XMVectorGetX(XMVector3LengthSq(tangent))*dt/(2.f*distance);
    allowed-=curve;
    float blend=std::clamp(m_swingAge/(std::max)(.01f,m_swingBlend),0.f,1.f);
    if(outward>allowed){
        // Higher speed requires v^2/r centripetal acceleration to hold the same arc.
        const float centripetal=XMVectorGetX(XMVector3LengthSq(tangent))/(std::max)(2.f,distance);
        const float tensionLimit=(std::min)(600.f,120.f+centripetal);
        float correction=(std::min)(outward-allowed,tensionLimit*dt)*blend;
        m_swingTension=correction/dt;
        if (m_swingTension > .5f) m_swingLoaded=true;
        velocity=XMVectorSubtract(velocity,XMVectorScale(n,correction));
        // Redirect part of the radial energy into the existing arc instead of
        // discarding all of it at catch. No new direction is invented at zero tangent.
        const float tangentSpeed=XMVectorGetX(XMVector3Length(tangent));
        const float energyLost=(std::max)(0.f,outward*outward-(outward-correction)*(outward-correction));
        if(tangentSpeed>1.f && !body.IsGrounded() && energyLost>0.f) {
            const float highDive=IsBridgeSwing()?HighDiveWeight(m_bridgeCatchDescent):0.f;
            const float retention=std::clamp(m_swingCatchRetention+.2f*highDive,0.f,1.f);
            const float gain=(std::min)((45.f+15.f*highDive)*dt,
                std::sqrt(tangentSpeed*tangentSpeed+energyLost*retention)-tangentSpeed);
            velocity=XMVectorAdd(velocity,XMVectorScale(tangent,gain/tangentSpeed));
        }
    }
    XMFLOAT3 result;XMStoreFloat3(&result,velocity);body.SetVelocity(result);
    if(IsBridgeSwing() && m_swingLoaded && result.y>0.f)
        m_highDiveCredit=(std::max)(m_highDiveCredit,HighDiveWeight(m_bridgeCatchDescent));
}

float DualWireActionController::ScoreSwingAnchor(const DirectX::XMFLOAT3& anchor,const DirectX::XMFLOAT3& position,
    const DirectX::XMFLOAT3& velocity,const DirectX::XMFLOAT3& heading)
{
    using namespace DirectX;
    auto radial=XMVectorSubtract(XMLoadFloat3(&anchor),XMLoadFloat3(&position));
    float distance=XMVectorGetX(XMVector3Length(radial));
    if(distance<2.f || !std::isfinite(distance))return -999.f;
    auto n=XMVectorScale(radial,1.f/distance);
    auto v=XMLoadFloat3(&velocity);float speed=XMVectorGetX(XMVector3Length(v));
    float radialSpeed=speed>.1f?XMVectorGetX(XMVector3Dot(XMVectorScale(v,1.f/speed),n)):0.f;
    auto h=XMLoadFloat3(&heading);
    auto tangent=XMVectorSubtract(h,XMVectorScale(n,XMVectorGetX(XMVector3Dot(h,n))));
    float alignment=XMVectorGetX(XMVector3Length(tangent));
    float height=std::clamp((anchor.y-position.y)/20.f,-1.f,1.f);
    float ahead=std::clamp(((anchor.x-position.x)*heading.x+(anchor.z-position.z)*heading.z)/20.f,-1.f,1.f);
    return 2.f*alignment+2.f*height+ahead-2.f*(std::max)(0.f,-radialSpeed);
}
DirectX::XMFLOAT3 DualWireActionController::SteerSwing(const DirectX::XMFLOAT3& velocity,
    const DirectX::XMFLOAT3& normal,const DirectX::XMFLOAT3& heading,float radians)
{
    using namespace DirectX;
    auto n=XMLoadFloat3(&normal),v=XMLoadFloat3(&velocity);
    float radialSpeed=XMVectorGetX(XMVector3Dot(v,n));
    auto tangent=XMVectorSubtract(v,XMVectorScale(n,radialSpeed));
    float speed=XMVectorGetX(XMVector3Length(tangent));
    auto desired=XMLoadFloat3(&heading);
    desired=XMVectorSubtract(desired,XMVectorScale(n,XMVectorGetX(XMVector3Dot(desired,n))));
    if(speed<.001f || radians<=0 || XMVectorGetX(XMVector3LengthSq(desired))<.0001f)return velocity;
    auto from=XMVectorScale(tangent,1.f/speed);desired=XMVector3Normalize(desired);
    float cosine=std::clamp(XMVectorGetX(XMVector3Dot(from,desired)),-1.f,1.f);
    float sine=XMVectorGetX(XMVector3Dot(n,XMVector3Cross(from,desired)));
    float angle=std::clamp(std::atan2(sine,cosine),-radians,radians);
    auto rotated=XMVector3TransformNormal(tangent,XMMatrixRotationAxis(n,angle));
    XMFLOAT3 result;XMStoreFloat3(&result,XMVectorAdd(rotated,XMVectorScale(n,radialSpeed)));return result;
}
