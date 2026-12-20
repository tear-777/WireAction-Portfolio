#include "TraversalWireVisuals.h"
#include "DualWireActionController.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    constexpr float GroundSagSettleSeconds = .08f;
    constexpr float PullBlendSeconds = .06f;
    constexpr float MaxFlightAfterLoad = .05f;

    float CastDepthRatio(FXMVECTOR start, FXMVECTOR target, const TraversalWireVisuals::View& view)
    {
        // Sample once so looking sideways mid-shot cannot pull a flying tip backwards.
        const auto eye = XMLoadFloat3(&view.eye);
        const auto direction = XMLoadFloat3(&view.forward);
        const float nearDepth = XMVectorGetX(XMVector3Dot(start - eye, direction));
        const float farDepth = XMVectorGetX(XMVector3Dot(target - eye, direction));
        return nearDepth > .1f ? std::clamp(farDepth / nearDepth, 1.f, 28.f) : 1.f;
    }
}

void TraversalWireVisuals::BeginNormalCast(XMFLOAT3 waist, float verticalSpeed, bool groundLaunch)
{
    // Leave time for the planted cable to settle before a ground takeoff.
    const float dive = std::clamp(-verticalSpeed / 24.f, 0.f, 1.f);
    m_cast = groundLaunch ? Cast{waist, .115f, .255f, CastPhase::Ground}
                          : Cast{waist, std::lerp(.06f,.045f,dive), std::lerp(.115f,.078f,dive), CastPhase::Air};
    m_reelAge.reset();
    m_lastDrawn={};
    m_arrival.fill(Arrival{true});
}

void TraversalWireVisuals::BeginSwingCast(XMFLOAT3 waist)
{
    m_cast = Cast{waist, .075f, .135f, CastPhase::Swing};
    m_reelAge.reset();
    m_lastDrawn={};
    m_arrival.fill(Arrival{true});
}

void TraversalWireVisuals::BeginReel()
{
    if (m_reelAge || (!m_lastDrawn[0] && !m_lastDrawn[1])) return;
    // Forget support and load state immediately, retaining just the last visible curves.
    const auto released=m_lastDrawn;
    *this={};
    m_lastDrawn=released;
    m_reelAge=0.f;
}

void TraversalWireVisuals::AppendReel(std::vector<WireSegment>& wires, const View& view, XMFLOAT3 right)
{
    const size_t first=wires.size();
    for (int i=0;i<2;++i) {
        if (!m_lastDrawn[i]) continue;
        auto wire=*m_lastDrawn[i];
        const auto outward=XMLoadFloat3(&right)*(i ? 1.f : -1.f);
        const float length=XMVectorGetX(XMVector3Length(XMLoadFloat3(&wire.end)-XMLoadFloat3(&wire.start)));
        const float duration=(std::min)(.16f,.075f+.0035f*length);
        if (!wire.ReelIn(view.nozzles[i],outward,*m_reelAge/duration)) {
            m_lastDrawn[i].reset();
            continue;
        }
        // A shared contact has one visible head until the two cables separate.
        if (!wire.fadeOut && !wire.showTip && (wires.size()==first ||
            XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&wire.end)-XMLoadFloat3(&wires[first].end)))>.12f*.12f))
            wire.showTip=true;
        wires.push_back(wire);
    }
    if (!m_lastDrawn[0] && !m_lastDrawn[1]) m_reelAge.reset();
}

void TraversalWireVisuals::AdvanceCast(float dt)
{
    if (dt <= 0.f) return;
    if (m_reelAge) {
        *m_reelAge+=dt;
        return;
    }
    for (auto& arrival : m_arrival)
        arrival.age = (std::min)((std::max)(WireSegment::WaveSeconds, WireSegment::FlashSeconds), arrival.age + dt);
    if (!m_cast) return;
    if (m_cast->loadAge && m_cast->loadDrawn)
        *m_cast->loadAge = (std::min)(WireSegment::WaveSeconds, *m_cast->loadAge + dt);
    const float settle = m_cast->phase == CastPhase::Ground ? GroundSagSettleSeconds : 0.f;
    m_cast->elapsed = (std::min)(m_cast->maxTravelSeconds + settle, m_cast->elapsed + dt * m_cast->flightRate);
}

void TraversalWireVisuals::PullTaut(float strength)
{
    if (!m_cast || m_cast->loadAge) return;
    // Physics and the reel cue can load almost immediately. Finish the visible throw
    // over the next few frames rather than snapping its head from the belt to the wall.
    m_cast->loadAge = 0.f;
    m_cast->flightRate = (std::max)(1.f, (m_cast->maxTravelSeconds - m_cast->elapsed) / MaxFlightAfterLoad);
    m_cast->strength = std::clamp(strength, 0.f, 1.f);
}

bool TraversalWireVisuals::ShapeCast(WireSegment& wire, FXMVECTOR outward, FXMVECTOR forward,
                                     Arrival& arrival, const View& view) const
{
    const auto start = XMLoadFloat3(&wire.start);
    const auto target = XMLoadFloat3(&wire.end);
    const float reach = XMVectorGetX(XMVector3Length(target - XMLoadFloat3(&m_cast->origin)));
    const float travelTime = std::lerp(m_cast->minTravelSeconds, m_cast->maxTravelSeconds, reach / (reach + 18.f));
    float progress = 1.f;
    if (arrival.pending && m_cast->elapsed < travelTime) {
        if (arrival.depthRatio == 0.f) arrival.depthRatio = CastDepthRatio(start, target, view);
        // Equal world-space steps would cover most of the screen in the first frame.
        // Invert perspective along the chord and leave only the head outside the nozzle at t=0.
        const float t = m_cast->elapsed / travelTime;
        const float along = t / (t + (1.f - t) * arrival.depthRatio);
        const float span = XMVectorGetX(XMVector3Length(target - start));
        progress = std::lerp(.12f / (std::max)(.12f,span), 1.f, along);
        XMStoreFloat3(&wire.end, XMVectorLerp(start, target, progress));
        wire.headEmphasis = 1.f;
        if (m_cast->phase != CastPhase::Air || m_cast->loadAge) {
            wire.bow = {};
            return progress >= 1.f;
        }
    } else if (m_cast->loadAge) {
        const float age = arrival.pending ? 0.f : (std::min)(*m_cast->loadAge, arrival.age);
        const float t = (std::min)(1.f, age / PullBlendSeconds);
        XMStoreFloat3(&wire.bow, XMLoadFloat3(&wire.bow) * (.38f * t * t * (3.f - 2.f * t)));
        return true;
    }
    if (m_cast->phase == CastPhase::Swing) return true;
    if (m_cast->phase == CastPhase::Ground) {
        const float settle = std::clamp((m_cast->elapsed - travelTime) / GroundSagSettleSeconds, 0.f, 1.f);
        const float sag = (std::min)(.30f, reach * .025f);
        wire.bow = {0.f, -sag * settle * settle * (3.f - 2.f * settle), 0.f};
        wire.bowFraction = (std::min)(1.f, 8.f / (std::max)(1.f, reach));
        return true;
    }
    // The first metres of a foreshortened throw are close to the lens. Paying out
    // the full slack here would form a loop around the arms before the tip gets away.
    const float scale = (std::min)(1.f, reach * progress / 5.f) * std::lerp(.10f,1.f,progress);
    const auto down = XMVectorSet(0.f, -1.f, 0.f, 0.f);
    const float flex = 4.f * progress * (1.f - progress) * scale;
    if (progress < 1.f) {
        // The free tip sags in flight. Both its offset and the trailing curl vanish at contact.
        XMStoreFloat3(&wire.end, XMLoadFloat3(&wire.end) + (down * .32f + outward * .16f) * flex);
        XMStoreFloat3(&wire.tipBow, (down * .48f - forward * .22f) * flex);
    }
    // Once planted the tip stays put; the visibly loose section remains near the belt until load.
    XMStoreFloat3(&wire.bow, XMLoadFloat3(&wire.bow) * (progress * progress) +
        (outward * .68f + down * .52f - forward * .30f) * scale);
    return progress >= 1.f;
}

void TraversalWireVisuals::UpdateTurn(XMFLOAT3 velocity, float dt)
{
    if (dt<=0.f) return;
    const bool moving=std::hypot(velocity.x,velocity.z)>2.f;
    const float heading=std::atan2(velocity.x,velocity.z);
    float target=0.f;
    if (moving && m_hasHeading) {
        const float rate=std::remainder(heading-m_heading,XM_2PI)/dt;
        target=std::clamp(rate/XMConvertToRadians(70.f),-1.f,1.f);
    }
    m_turn+=(target-m_turn)*(-std::expm1(-dt/.09f));
    m_hasHeading=moving;
    m_heading=heading;
}

void TraversalWireVisuals::Contact::Set(const PhysicsWorld& world, ColliderId collider, XMFLOAT3 point)
{
    XMFLOAT3 center;
    XMFLOAT4 rotation;
    id = InvalidColliderId;
    if (!world.GetColliderCenter(collider,center) || !world.GetColliderOrientation(collider,rotation)) return;
    id = collider;
    XMStoreFloat3(&local,XMVector3InverseRotate(XMLoadFloat3(&point)-XMLoadFloat3(&center),XMLoadFloat4(&rotation)));
}

bool TraversalWireVisuals::Contact::Resolve(const PhysicsWorld& world, XMFLOAT3& point) const
{
    XMFLOAT3 center;
    XMFLOAT4 rotation;
    if (id == InvalidColliderId || !world.GetColliderCenter(id,center) || !world.GetColliderOrientation(id,rotation)) return false;
    XMStoreFloat3(&point,XMLoadFloat3(&center)+XMVector3Rotate(XMLoadFloat3(&local),XMLoadFloat4(&rotation)));
    return true;
}

namespace
{
    constexpr float MinContactGap = 3.f;
    constexpr float SearchReachScale = 1.5f;
    constexpr float NormalSlope = 1.43f; // tan(55 degrees)
    constexpr float WideSlope = 4.70f;   // tan(78 degrees)

    // The drive target defines left/right even when the player is looking sideways.
    XMVECTOR TravelAxis(const DualWireActionController& traversal, XMFLOAT3 waist, XMFLOAT3 forward)
    {
        XMFLOAT3 target;
        if (traversal.TryGetDriveTarget(target) && std::hypot(target.x-waist.x,target.z-waist.z)>.1f)
            forward={target.x-waist.x,0.f,target.z-waist.z};
        if (std::hypot(forward.x,forward.z)<.001f) return g_XMIdentityR2;
        return XMVector3Normalize(XMVectorSet(forward.x,0.f,forward.z,0.f));
    }

    int CompanionSide(const DualWireActionController& traversal, XMFLOAT3 waist, XMFLOAT3 forward)
    {
        const auto& left=traversal.GetLeftWire();
        const auto& right=traversal.GetRightWire();
        if (traversal.UsesSwingArc() && !traversal.IsPillarOrbit()) return -1;
        if (!left.IsAttached()) return 0;
        if (!right.IsAttached()) return 1;
        if (traversal.IsPillarOrbit() || left.GetAnchorColliderId()!=right.GetAnchorColliderId()) return -1;

        // A centre probe can produce two contacts only 16 cm either side of the same point.
        // Split only this near-coincident pair in normal travel, keeping the nearer-side wire.
        const auto a=XMLoadFloat3(&left.GetAnchorPoint()), b=XMLoadFloat3(&right.GetAnchorPoint());
        if (XMVectorGetX(XMVector3LengthSq(a-b))>=.8f*.8f) return -1;
        const auto lateral=XMVector3Cross(g_XMIdentityR1,TravelAxis(traversal,waist,forward));
        return XMVectorGetX(XMVector3Dot((a+b)*.5f-XMLoadFloat3(&waist),lateral))>0.f ? 0 : 1;
    }

    XMVECTOR OppositeSide(XMVECTOR axis, XMVECTOR offsetFromWaist, float side)
    {
        const auto right=XMVector3Cross(g_XMIdentityR1,axis);
        const float offset=XMVectorGetX(XMVector3Dot(offsetFromWaist,right));
        return right*(std::abs(offset)>.35f ? (offset>0.f ? -1.f : 1.f) : side);
    }

    PhysicsRaycastHit FindOppositeFacade(const PhysicsWorld& world, ColliderId player, XMFLOAT3 nozzle,
        XMFLOAT3 waist, const WireActionController& support, FXMVECTOR axis, FXMVECTOR across)
    {
        const auto origin=XMLoadFloat3(&waist);
        const auto start=XMLoadFloat3(&nozzle);
        const auto anchor=XMLoadFloat3(&support.GetAnchorPoint());
        const auto right=XMVector3Cross(g_XMIdentityR1,axis);
        const float offset=XMVectorGetX(XMVector3Dot(anchor-origin,right));
        const auto preferred=anchor-right*offset+across*(std::max)(3.f,std::abs(offset));
        const float reach=support.GetMaximumDistance();
        const float extended=reach*SearchReachScale;
        AxisAlignedBoundingBox volume;
        XMStoreFloat3(&volume.minimum,start-XMVectorReplicate(extended));
        XMStoreFloat3(&volume.maximum,start+XMVectorReplicate(extended));
        std::vector<ColliderId> nearby;
        world.OverlapAabb(volume,nearby,player,ToCollisionMask(CollisionLayer::WireAnchor));

        // Only search on acquisition. A narrow facade can fall between two fixed fan rays.
        const auto detail=ToCollisionMask(CollisionLayer::CompositeSurface);
        AxisAlignedBoundingBox cap;
        const auto held=support.GetAnchorColliderId();
        const bool onCap=(world.GetCollisionLayers(held)&detail) && world.GetAxisAlignedBox(held,cap);
        PhysicsRaycastHit best{};
        bool bestWide=true;
        float bestError=0.f;
        for (const auto id : nearby) {
            if (id==held || (world.GetCollisionLayers(id)&detail)) continue;
            AxisAlignedBoundingBox box;
            if (!world.GetAxisAlignedBox(id,box)) {
                if (!world.GetColliderCenter(id,box.minimum)) continue;
                box.maximum=box.minimum;
            }
            // A roof and the building directly underneath it are the same support.
            if (onCap && box.minimum.x<cap.maximum.x && box.maximum.x>cap.minimum.x &&
                box.minimum.z<cap.maximum.z && box.maximum.z>cap.minimum.z) continue;
            const auto low=XMLoadFloat3(&box.minimum), high=XMLoadFloat3(&box.maximum);
            const auto inset=XMVectorMin((high-low)*.2f,XMVectorReplicate(.4f));
            const auto aim=XMVectorClamp(preferred,low+inset,high-inset);
            const auto center=XMVectorSetY((low+high)*.5f,XMVectorGetY(aim));
            for (const auto point : {aim,center}) {
                const auto delta=point-start;
                if (XMVectorGetX(XMVector3Dot(delta,axis))<=0.f ||
                    XMVectorGetX(XMVector3Dot(delta,across))<=0.f) continue;
                XMFLOAT3 direction;
                const float length=XMVectorGetX(XMVector3Length(delta));
                if (length<3.f) continue;
                XMStoreFloat3(&direction,delta/length);
                PhysicsRaycastHit hit{};
                // The first surface must be the candidate, including when a non-anchor is in front.
                if (!world.Raycast({nozzle,direction},(std::min)(extended,length+.05f),hit,player) || hit.colliderId!=id ||
                    std::abs(hit.collision.normal.y)>.5f || hit.collision.distance<3.f) continue;
                const auto surface=XMLoadFloat3(&hit.collision.point);
                const float along=XMVectorGetX(XMVector3Dot(surface-origin,axis));
                const float lateral=XMVectorGetX(XMVector3Dot(surface-origin,across));
                if (lateral<1.f || lateral>along*WideSlope ||
                    XMVectorGetX(XMVector3LengthSq(surface-anchor))<MinContactGap*MinContactGap) continue;
                const bool wide=lateral>along*NormalSlope || hit.collision.distance>reach;
                const float error=XMVectorGetX(XMVector3LengthSq(surface-preferred));
                if (!best.colliderId || (wide!=bestWide ? !wide : error<bestError)) {
                    best=hit;
                    bestWide=wide;
                    bestError=error;
                }
                if (!wide || XMVector3Equal(aim,center)) break;
            }
        }
        return best;
    }

    // The camera only vetoes visible endpoints at launch. Never drag a cable along a screen edge.
    std::optional<XMFLOAT3> FindOpenEnd(const PhysicsWorld& world, ColliderId player, XMFLOAT3 nozzle,
        FXMVECTOR axis, FXMVECTOR across, float reach, const XMFLOAT4X4& viewProjection)
    {
        const auto start=XMLoadFloat3(&nozzle);
        const auto vp=XMLoadFloat4x4(&viewProjection);
        // Prefer a forward diagonal. Widen it for wide FOVs or aim higher over open water.
        for (const auto slope : {XMFLOAT2{.48f,.55f}, XMFLOAT2{.25f,.68f}, XMFLOAT2{.65f,1.65f}}) {
            const auto direction=XMVector3Normalize(axis*slope.x+across+g_XMIdentityR1*slope.y);
            const auto point=start+direction*reach;
            XMFLOAT4 clip{};
            XMStoreFloat4(&clip,XMVector3Transform(point,vp));
            const float margin=(std::max)(std::abs(clip.x),std::abs(clip.y));
            if (margin<=(std::max)(.01f,1.2f*clip.w)) continue;
            XMFLOAT3 ray{}, end{};
            XMStoreFloat3(&ray,direction);
            PhysicsRaycastHit obstacle{};
            if (world.Raycast({nozzle,ray},reach,obstacle,player)) continue;
            XMStoreFloat3(&end,point);
            return end;
        }
        return std::nullopt;
    }

    PhysicsRaycastHit FindAdjacentContact(const PhysicsWorld& world, ColliderId player, XMFLOAT3 source,
        XMFLOAT3 right, const WireActionController& support, float side, bool pillar)
    {
        const auto origin=XMLoadFloat3(&source);
        const auto anchor=XMLoadFloat3(&support.GetAnchorPoint());
        const auto lateral=XMLoadFloat3(&right)*side;
        const auto up=XMVectorSet(0,1,0,0);
        PhysicsRaycastHit hit{};
        const auto cast=[&](FXMVECTOR direction, float reach) {
            XMFLOAT3 unit;
            XMStoreFloat3(&unit,XMVector3Normalize(direction));
            return world.Raycast({source,unit},reach,hit,player) &&
                (world.GetCollisionLayers(hit.colliderId)&ToCollisionMask(CollisionLayer::WireAnchor));
        };
        const auto chord=anchor-origin;
        const float distance=XMVectorGetX(XMVector3Length(chord));
        if(distance>.01f && cast(chord,distance+.1f) && hit.colliderId==support.GetAnchorColliderId()) {
            const auto normal=XMLoadFloat3(&hit.collision.normal);
            if (!pillar) {
                // Spread along the visible face, never past its edge into empty space.
                auto along=XMVector3Cross(up,normal);
                if (XMVectorGetX(XMVector3LengthSq(along))<.01f) along=lateral;
                // On a side wall prefer the point farther ahead, on a front wall spread sideways.
                if (XMVectorGetX(XMVector3Dot(along,lateral+XMVector3Normalize(chord)*.25f))<0.f) along=-along;
                const float span=std::clamp(distance*.55f,6.f,16.f);
                const auto tryOffset=[&](FXMVECTOR offset) {
                    const auto delta=chord+offset;
                    const float length=XMVectorGetX(XMVector3Length(delta));
                    if (length<3.f || !cast(delta,(std::min)(length+.15f,support.GetMaximumDistance()*SearchReachScale)) ||
                        hit.colliderId!=support.GetAnchorColliderId() || hit.collision.distance<3.f) return false;
                    return XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&hit.collision.point)-anchor))>=MinContactGap*MinContactGap;
                };
                for (float gap : {span,span*.65f,MinContactGap+.15f}) {
                    for (float sign : {1.f,-1.f}) {
                        if (tryOffset(along*(gap*sign))) return hit;
                    }
                }
                if (std::abs(XMVectorGetY(normal))<.5f && (tryOffset(up*3.5f) || tryOffset(up*-3.5f))) return hit;
            }
            // Pillars and very small supports retain their compact pair of contacts.
            const auto offset=lateral*.7f-up*.8f;
            const auto tangent=offset-normal*XMVector3Dot(offset,normal);
            for(float sign : {1.f,-1.f}) {
                const auto delta=chord+tangent*sign;
                if (cast(delta,XMVectorGetX(XMVector3Length(delta))+.15f) && hit.colliderId==support.GetAnchorColliderId() &&
                XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&hit.collision.point)-anchor))<4.f) return hit;
            }
        }
        hit.colliderId=support.GetAnchorColliderId();
        hit.collision.point=support.GetAnchorPoint();
        return hit;
    }
}

void TraversalWireVisuals::Append(std::vector<WireSegment>& wires, const DualWireActionController& traversal,
    const PhysicsWorld& world, ColliderId player, XMFLOAT3 waist, XMFLOAT3 right, XMFLOAT3 forward,
    bool showColors, const View& view)
{
    const auto& left=traversal.GetLeftWire();
    const auto& rightWire=traversal.GetRightWire();
    if (!left.IsAttached() && !rightWire.IsAttached()) {
        if (m_reelAge) AppendReel(wires,view,right);
        else *this={};
        return;
    }
    m_reelAge.reset();
    m_lastDrawn={};
    const bool pillar=traversal.IsPillarOrbit();
    const bool straight=traversal.UsesSwingArc() && !pillar;
    if (pillar && m_cast && !m_cast->loadAge && m_cast->phase != CastPhase::Swing) {
        // An existing airborne shot can enter a turn before the first pull.
        m_cast->phase=CastPhase::Swing;
    }
    const WireActionController* physical[]{&left,&rightWire};
    std::array<std::uint64_t,2> revision{};
    XMFLOAT3 end[2]{};
    for (int i=0;i<2;++i) {
        const auto& wire=*physical[i];
        if (!wire.IsAttached()) {
            if (straight) m_arrival[i]={};
            continue;
        }
        revision[i]=wire.GetAttachmentRevision();
        end[i]=wire.GetAnchorPoint();
        if (revision[i]!=m_revision[i] && !m_arrival[i].pending) m_arrival[i]={};
    }
    const auto mode=pillar ? ContactMode::Pillar : (straight ? ContactMode::Bridge : ContactMode::Normal);
    if (revision!=m_revision || mode!=m_contactMode) {
        if (m_companionSide>=0 && !m_arrival[m_companionSide].pending) m_arrival[m_companionSide]={};
        m_companionSide=CompanionSide(traversal,waist,forward);
        m_companion={};
        m_openEnd.reset();
        m_revision=revision;
        m_contactMode=mode;
    }
    if (m_companionSide>=0) {
        const int missing=m_companionSide;
        if (!m_openEnd && !m_companion.Resolve(world,end[missing])) {
            // A replacement facade on entering a turn must not inherit the old glint.
            if (!m_arrival[missing].pending) m_arrival[missing]={};
            const float side=missing ? 1.f : -1.f;
            const auto& support=*physical[1-missing];
            PhysicsRaycastHit hit{};
            if (!pillar) {
                const auto axis=TravelAxis(traversal,waist,forward);
                const auto across=OppositeSide(axis,XMLoadFloat3(&support.GetAnchorPoint())-XMLoadFloat3(&waist),side);
                hit=FindOppositeFacade(world,player,view.nozzles[missing],waist,support,axis,across);
                if (!hit.colliderId && !physical[missing]->IsAttached())
                    m_openEnd=FindOpenEnd(world,player,view.nozzles[missing],axis,across,
                                         support.GetMaximumDistance(),view.viewProjection);
            }
            if (!m_openEnd) {
                if (!hit.colliderId)
                    hit=FindAdjacentContact(world,player,pillar ? waist : view.nozzles[missing],right,support,side,pillar);
                end[missing]=hit.collision.point;
                m_companion.Set(world,hit.colliderId,end[missing]);
            }
        }
        if (m_openEnd) end[missing]=*m_openEnd;
    }
    const size_t first=wires.size();
    for (int i=0;i<2;++i) {
        if (straight && !physical[i]->IsAttached()) continue;
        const float side=i ? 1.f : -1.f;
        WireSegment wire;
        wire.start=view.nozzles[i];
        wire.end=end[i];
        wire.fadeOut=i==m_companionSide && m_openEnd.has_value();
        wire.showTip=!wire.fadeOut;
        const float length=XMVectorGetX(XMVector3Length(XMLoadFloat3(&wire.end)-XMLoadFloat3(&wire.start)));
        // The inside cable straightens. Limit the outside bow on short cables near a wall.
        const float slack=straight ? 0.f : std::clamp(.18f-.68f*side*m_turn,.015f,.78f)*(std::min)(1.f,length*.075f);
        XMStoreFloat3(&wire.bow,(XMLoadFloat3(&right)*(.48f*side)-XMLoadFloat3(&forward)*.58f-XMVectorSet(0,.75f,0,0))*slack);
        const auto outward=XMLoadFloat3(&right)*side;
        auto& arrival=m_arrival[i];
        const bool arrived=!m_cast || ShapeCast(wire, outward, XMLoadFloat3(&forward), arrival, view);
        // Each side reaches its visual endpoint independently. Taking up slack is not a new hit.
        if (arrived && arrival.pending) arrival={false,0.f,true};
        if (wire.fadeOut) {
            wire.headEmphasis=0.f;
        } else if (arrived) {
            wire.contactFlash=WireSegment::ContactFlashAt(arrival.age);
            wire.headEmphasis=std::sqrt(wire.contactFlash);
        }
        if (arrived && arrival.originalContact && m_cast) {
            if (m_cast->loadAge) {
                wire.AddTensionWave((std::min)(*m_cast->loadAge,arrival.age), m_cast->strength, outward);
            } else if (m_cast->phase==CastPhase::Swing) {
                // The head can be planted on the beam well before the waist takes the load.
                const float settle=(std::min)(1.f, arrival.age/GroundSagSettleSeconds);
                wire.bow.y-=(std::min)(.18f, length*.018f)*settle*settle*(3.f-2.f*settle);
            }
        }
        if (arrived && wires.size()>first &&
            XMVectorGetX(XMVector3LengthSq(XMLoadFloat3(&wire.end)-XMLoadFloat3(&wires[first].end)))<1.e-6f)
            wire.showTip=false;
        if (showColors) wire.tint=traversal.GetSwingSide()==i+1 ? XMFLOAT3{1,.65f,.08f} : XMFLOAT3{.2f,.65f,1};
        m_lastDrawn[i]=wire;
        wires.push_back(wire);
    }
    if (m_cast && m_cast->loadAge) m_cast->loadDrawn=true;
}
