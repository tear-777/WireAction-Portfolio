#pragma once
#include "HarborIsland.h"

namespace PortIsland
{
// Plan coordinates in metres from the north-west corner. Physics uses Y up and Z east.
inline constexpr float StreetsX[]{-70,90,250,405,538,663,789,925,1060,1180,1310,1435,1570,1694,1824,1945,2095,2250,2415,2550,2680,2810,2950,3085,3220,3350,3485,3610,3760,3910,4070};
inline constexpr float StreetsY[]{-65,69,194,317,455,581,710,862,1001,1130,1255,1380,1504,1620,1742,1870,2000,2140,2270,2405,2545,2680,2830};
inline constexpr float MajorX[]{405,925,1435,1945,2415,3220};
inline constexpr float RoadWidthX(float east)
{
    for (float x : MajorX) if (x == east) return x == 1435 ? 44.f : 35.f;
    return east == 2680 ? 29.f : 15.f;
}
inline constexpr float RoadWidthY(float south)
{
    if (south == 710) return 46.f;
    if (south == 1001 || south == 1742 || south == 2140) return 39.f;
    return south == 1255 || south == 455 ? 27.f : 15.f;
}
inline constexpr CollisionMask Solid = ToCollisionMask(CollisionLayer::World) | ToCollisionMask(CollisionLayer::WireAnchor);
inline DirectX::XMFLOAT3 Point(float east, float south, float height)
{
    return {south - 1400.f, height, east - 2000.f};
}
inline void Box(std::vector<HarborIsland::Part>& parts, HarborIsland::Material material,
                float east, float south, float bottom, float width, float depth, float height,
                CollisionMask layers = 0, bool detail = false, bool bridgeDeck = false)
{
    parts.push_back({Point(east,south,bottom+.5f*height), {depth*.5f,height*.5f,width*.5f},
                     material,layers,HarborIsland::Shape::Box,detail,{},bridgeDeck});
}
void Beam(std::vector<HarborIsland::Part>& parts, HarborIsland::Material material,
          DirectX::XMFLOAT3 a, DirectX::XMFLOAT3 b, float radius);
bool IsLand(float east, float south);
struct PlanPoint { float east, south; };
std::span<const PlanPoint> Shoreline();
float River(float east);
float ChannelWidth(float east);
// Record the original geometry owned by a site as it is built. Model placement
// never depends on hard-coded array indices and never removes a collider.
enum class SiteKind
{
    Block, Stepped, Gable, Warehouse, Curved, CentralTower, Canyon, Clock, Beacon,
    Observatory, Wheel, Stadium, Crane, Bridge, CanalLight, RiverMast, RiverStation,
    Viaduct, ViaductPier, TurnMast, TwinTower, SkyGallery, ParkElm
};
struct Site
{
    SiteKind kind;
    size_t begin, end;
    float east, south;
    unsigned variation;
};
struct Plan
{
    std::vector<HarborIsland::Part> parts;
    std::vector<Site> sites;
    void Record(SiteKind kind, size_t start, float east, float south, unsigned variation = 0)
    {
        sites.push_back({kind,start,parts.size(),east,south,variation});
    }
};
void AppendBuildings(Plan& plan);
void AppendTerrain(Plan& plan);
const Plan& CityPlan();
std::span<const HarborIsland::Part> Layout();
bool NearBridge(const DirectX::XMFLOAT3& position);
struct LaunchSite { DirectX::XMFLOAT3 feet; float headingDegrees; };
inline const LaunchSite West{Point(647,710,93.025f),0};
inline const LaunchSite Tower{Point(1759,831,275.025f),90};
inline const LaunchSite Street{Point(647,710,.05f),0};
}
