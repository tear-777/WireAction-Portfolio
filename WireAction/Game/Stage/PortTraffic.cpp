#include "PortTraffic.h"
#include <algorithm>
#include <cmath>

namespace
{
using namespace CityModel;
// Endpoints are the centres of the two turning circles in map metres.
// Counterparts run half a lap apart. Offset the southern pair so one
// still serves mid-channel while the other pair rounds the ends of the bay.
struct Circuit
{
    float west, southAtWest, east, southAtEast, radius;
};
constexpr Circuit north{2736,1350,3040,1336,60};
constexpr Circuit south{2728,1646,3041,1646,58};
constexpr float lapSeconds = 200.f;

struct Vessel
{
    unsigned model;
    float size;
    const Circuit* circuit;
    float phaseSeconds;
};
constexpr float northPhase=-21.f, southPhase=36.f;
constexpr Vessel fleet[]{
    {CargoShip,1.34f,&north,northPhase},
    {CraneShip,1.16f,&south,southPhase},
    {CargoShip,1.40f,&north,northPhase + lapSeconds*.5f},
    {CargoShip,1.32f,&south,southPhase + lapSeconds*.5f},
    {Ferry,1.06f,nullptr,33}
};

float Wrap(double t, float period)
{
    const double remainder=std::fmod(t,period);
    return static_cast<float>(remainder<0 ? remainder+period : remainder);
}

// The ferry has a bow at either end. Coast at constant speed across the bay
// and brake over the final metres before accelerating away from each quay.
void FerryCrossing(PortPlacement& ship, double time)
{
    constexpr float leg=72.f, ramp=6.f, start=1260.f, finish=1800.f;
    constexpr float speed=(finish-start)/(leg-ramp);
    const float t=Wrap(time,2*leg);
    const bool returning=t>=leg;
    const float elapsed=returning ? t-leg : t;
    const float ease=(std::min)(elapsed,leg-elapsed);
    float distance=speed*(elapsed-.5f*ramp);
    if (ease<ramp) {
        const float braking=speed*.5f*ease*ease/ramp;
        distance=elapsed<ramp ? braking : finish-start-braking;
    }
    ship.position=PortIsland::Point(3450,returning ? finish-distance : start+distance,
                                    HarborIsland::WaterSurfaceY);
    ship.yaw=-DirectX::XM_PIDIV2;
    ship.speed=(returning ? -speed : speed)*(std::min)(1.f,ease/ramp);
}

void FollowCircuit(PortPlacement& ship, const Circuit& path, double time)
{
    const float east=path.east-path.west, southward=path.southAtEast-path.southAtWest;
    const float leg=std::hypot(east,southward);
    const float half=leg+DirectX::XM_PI*path.radius;
    ship.speed=2.f*half/lapSeconds;
    const float t=Wrap(time,lapSeconds);
    const bool back=t>=lapSeconds*.5f;
    const float distance=(back ? t-lapSeconds*.5f : t)*ship.speed;

    // Parameterise by distance along the centreline. The straight and half
    // circle have matching tangents, so the bow never jumps at a turnaround.
    const float turn=(std::max)(0.f,distance-leg)/path.radius;
    const float u=(std::min)(leg,distance)+path.radius*std::sin(turn);
    const float v=-path.radius*std::cos(turn);
    const float along=back ? leg-u : u;
    const float across=back ? -v : v;
    ship.position=PortIsland::Point(path.west+(east*along-southward*across)/leg,
                                    path.southAtWest+(southward*along+east*across)/leg,
                                    HarborIsland::WaterSurfaceY);
    ship.yaw=std::atan2(southward,east)+turn+(back ? 0.f : DirectX::XM_PI);
}

// Local metres at the mounting plate before hull scaling.
DirectX::XMFLOAT3 FanMount(unsigned model)
{
    if (model==CargoShip) return {0,17,0};
    if (model==CraneShip) return {0,8.5f,3};
    return {0,17.08f,.5f};
}

OrientedBoundingBox HullPart(OrientedBoundingBox local, const PortPlacement& ship)
{
    using namespace DirectX;
    const auto rotation=XMQuaternionRotationNormal(XMVectorSet(0,1,0,0),ship.yaw);
    XMStoreFloat4(&local.orientation,rotation);
    XMStoreFloat3(&local.center, XMVectorAdd(XMLoadFloat3(&ship.position),
        XMVector3Rotate(XMLoadFloat3(&local.center),rotation)));
    return local;
}

// Metres relative to the waterline in Art/City/EastBay. Keep crane openings
// empty. A single box around a vessel would block flight above the deck.
template<class Emit>
void ShipBoxes(const Vessel& b, Emit emit)
{
    auto box=[&](float z,float width,float length,float bottom,float top) {
        const float half=b.size*.5f;
        emit(OrientedBoundingBox{{0,(bottom+top)*half,z*b.size},
                                  {width*half,(top-bottom)*half,length*half}});
    };
    if (b.model==CargoShip) {
        box(2,21,82,-2,6);
        box(-42,11,8,-1,6);
        box(-5.5f,18,47,6,17);
        box(27.5f,17,13,6,23);
        box(27,1.5f,1.5f,23,36);
        for (float z : {-16.f,10.f}) {
            box(z,3.6f,3.6f,17,34);
            for (int i=0;i<4;++i)
                box(z+std::copysign(1.75f+3.5f*i,z),2,3.5f,33+1.5f*i,35.5f+1.5f*i);
        }
    } else if (b.model==CraneShip) {
        box(0,20,62,-2,5);
        box(21,15,12,5,17);
        box(23,1.5f,1.5f,17,25);
        box(-14,12,12,5,13);
        box(-14,6,5.3f,13,29);
        box(-6,6,3.6f,24.5f,29.1f);
        box(-11,2,2,29,44);
        box(-29,3.5f,2.1f,27.9f,48);
        for (int i=0;i<6;++i)
            box(-15.25f-2.5f*i,3.5f,2.5f,28+19.f*i/6,30+19.f*(i+1)/6);
        box(3,9,9,5,8.5f);
    } else {
        box(0,17,56,-2,5);
        box(1.5f,15,41,5,14);
        box(-10,1.5f,1.5f,14,27);
        box(.5f,8,17,16.5f,17.08f);
    }
    const auto mount=FanMount(b.model);
    box(mount.z,5.6f,5.6f,mount.y,mount.y+1.08f);
}
}

PortTraffic::~PortTraffic()
{
    m_world.RemoveColliders(m_ids);
}

DirectX::XMFLOAT3 PortTraffic::FanPosition(const PortPlacement& ship)
{
    const auto local=FanMount(ship.model);
    const float offset=local.z*ship.scale.z;
    return {ship.position.x+offset*std::sin(ship.yaw),
        ship.position.y+local.y*ship.scale.y,ship.position.z+offset*std::cos(ship.yaw)};
}

PortPlacement PortTraffic::SampleShip(size_t index, double elapsedSeconds)
{
    if (index>=std::size(fleet)) return {};
    const auto& b=fleet[index];
    PortPlacement ship{b.model,{}, {b.size,b.size,b.size},0};
    const double time=elapsedSeconds+b.phaseSeconds;
    if (b.circuit) FollowCircuit(ship,*b.circuit,time);
    else FerryCrossing(ship,time);
    return ship;
}

bool PortTraffic::Initialize()
{
    if (!m_ids.empty()) return false;
    constexpr auto layers=PortIsland::Solid | ToCollisionMask(CollisionLayer::CompositeSurface)
        | ToCollisionMask(CollisionLayer::Vessel);
    for (const auto& vessel : fleet) {
        const auto ship=m_moving.size();
        m_moving.push_back(SampleShip(ship,0));
        ShipBoxes(vessel,[&](const auto& box){
            const auto id=m_world.AddOrientedBox(HullPart(box,m_moving[ship]),layers);
            m_ids.push_back(id);
            m_parts.push_back({id,ship,box});
        });
    }
    if (std::find(m_ids.begin(),m_ids.end(),InvalidColliderId)!=m_ids.end()) return false;
    return true;
}

void PortTraffic::Update(float seconds)
{
    m_elapsed+=(std::max)(0.f,seconds);
    for (size_t i=0;i<m_moving.size();++i) {
        auto& ship=m_moving[i];
        ship=SampleShip(i,m_elapsed);
        if (i==m_activeFan) ship.updraftPulse=GustStrength();
    }
    for (const auto& part : m_parts)
        m_world.UpdateOrientedBox(part.id,HullPart(part.local,m_moving[part.ship]));
}

void PortTraffic::ResetUpdraft()
{
    if (m_activeFan<m_moving.size()) m_moving[m_activeFan].updraftPulse=0.f;
    m_activeFan=SIZE_MAX;
    m_windRise=false;
}

float PortTraffic::GustStrength() const
{
    if (m_activeFan>=m_moving.size()) return 0.f;
    const float t=std::clamp(static_cast<float>(m_elapsed-m_entryTime)/PulseSeconds,0.f,1.f);
    return (1.f-t)*(1.f-t)*(1.f+2.f*t);
}

bool PortTraffic::ApplyUpdraft(DirectX::XMFLOAT3 feet, float& upwardSpeed)
{
    constexpr float releaseRadius=PlumeRadius+8.f;
    constexpr float catchTime=.18f, launchSpeed=34.f;
    const auto distanceSq=[&](DirectX::XMFLOAT3 fan) {
        const float x=feet.x-fan.x,z=feet.z-fan.z;
        return x*x+z*z;
    };
    if (m_activeFan<m_moving.size()) {
        const auto fan=FanPosition(m_moving[m_activeFan]);
        const float age=static_cast<float>(m_elapsed-m_entryTime);
        // Finish the pull even on a fast pass. Rearm only after lateral exit
        // so falling through the top of the plume cannot keep the player aloft.
        if (age<catchTime && feet.y>=fan.y) {
            const float t=age/catchTime;
            const float floor=std::lerp(m_entrySpeed,launchSpeed,t*(2.f-t));
            upwardSpeed=(std::max)(upwardSpeed,floor);
        }
        if (age>=catchTime && upwardSpeed<=0.f) m_windRise=false;
        if (age>PulseSeconds && !RisingOnWind() && distanceSq(fan)>releaseRadius*releaseRadius) ResetUpdraft();
        return false;
    }
    for (size_t i=0;i<m_moving.size();++i) {
        const auto fan=FanPosition(m_moving[i]);
        const float height=feet.y-fan.y;
        if (height<0 || height>LiftHeight) continue;
        // The spiral widens above the fan. Keep low passes over adjacent cargo clear.
        const float radius=(std::min)(PlumeRadius, 4.5f*m_moving[i].scale.x + height*.4f);
        if (distanceSq(fan)>radius*radius) continue;
        m_activeFan=i;
        m_entryTime=m_elapsed;
        m_windRise=true;
        m_entrySpeed=std::clamp(upwardSpeed,8.f,launchSpeed);
        m_moving[i].updraftPulse=1.f;
        upwardSpeed=(std::max)(upwardSpeed,m_entrySpeed);
        return true;
    }
    return false;
}
