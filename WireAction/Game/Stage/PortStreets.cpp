#include "PortCityLayout.h"
#include <algorithm>
#include <cmath>

namespace PortStreet
{
District Style(float east, float south)
{
    if (east >= 2500) return District::Bay;
    if (south > PortIsland::River(east))
    {
        if (east < 930) return District::Docks;
        if (east < 1950 && south < 2350) return District::OldTown;
    }
    return District::City;
}

bool IsGridSurface(const HarborIsland::Part& p)
{
    // PortTerrain::Street lays the road and its original centre stripe below
    // 9 cm. Leave quay paint, bridge stairs, launch markings and diagonals alone.
    using HarborIsland::Material;
    return p.shape == HarborIsland::Shape::Box && !p.layers &&
           (p.material == Material::Road || p.material == Material::Paint) &&
           p.center.y > 0 && p.center.y + p.half.y < .09f;
}
}

namespace
{
struct Strip
{
    float axis, start, end, half;
    bool eastWest;
};

struct Crossing { float start, end; };

// Use the clipped, visible streets. Searching the regular grid itself would also
// put crosswalks on the river bank and at the seams of the western Blender kit.
void Tile(std::vector<PortStreet::Panel>& panels, const Strip& road, const std::vector<Strip>& streets)
{
    std::vector<Crossing> crossings;
    for (const auto& other : streets)
    {
        if (other.eastWest == road.eastWest ||
            road.axis-road.half < other.start || road.axis+road.half > other.end ||
            other.axis-other.half < road.start || other.axis+other.half > road.end) continue;
        crossings.push_back({other.axis-other.half, other.axis+other.half});
    }
    std::sort(crossings.begin(),crossings.end(),[](Crossing a,Crossing b){ return a.start < b.start; });
    auto put = [&](float from,float to,float d0,float d1,bool junction=false)
    {
        if (to <= from) return;
        const float mid=(from+to)*.5f;
        const auto style=road.eastWest ? PortStreet::Style(mid,road.axis) : PortStreet::Style(road.axis,mid);
        panels.push_back({road.axis,from,to,road.half,road.eastWest,junction,style,d0,d1});
    };
    float start=road.start;
    // Interpolate metres to the crossing only in the first 15 metres of
    // each approach. Street paint and the road share a single depth value.
    auto span = [&](float finish,bool crosses)
    {
        const float reach=(std::min)(15.f,(finish-start)*.5f);
        const float a=start>road.start ? reach : 0.f;
        const float b=crosses ? reach : 0.f;
        put(start,start+a,0,a);
        put(start+a,finish-b,16,16);
        put(finish-b,finish,b,0);
    };
    for (const auto& cross : crossings)
    {
        span(cross.start,true);
        if (road.eastWest) put(cross.start,cross.end,0,0,true);
        start=cross.end;
    }
    span(road.end,false);
}

// Only use the coloured curb lane of a full-width boulevard, between its
// approach markings. Keep the west kit, diagonals and bridge run-ups clear.
void ParkAtCurb(PortCityLayout& city,const PortStreet::Panel& panel)
{
    if (panel.halfWidth<17 || panel.junction || panel.atStart!=16 || panel.atEnd!=16 ||
        panel.end-panel.start<44) return;
    using namespace CityModel;
    const int seed=int(panel.axis+panel.start*3);
    for (int side : {-1,1})
    {
        if ((seed+side)%4==0) continue;
        const float along=panel.start+(panel.end-panel.start)*(side>0 ? .38f : .67f);
        const float across=panel.axis+side*(panel.halfWidth-6.25f);
        const float x=panel.eastWest ? along : across;
        const float y=panel.eastWest ? across : along;
        if ((x<1335 && y>575 && y<870) ||
            (x>1310 && x<1570 && y>1340 && y<1630) ||
            (x>1970 && x<2390 && y>730 && y<1200) ||
            (x>3080 && x<3360 && y>953 && y<1980) ||
            std::abs(y-PortIsland::River(x))<162 ||
            std::abs(y-1126+(x-543)*.4973f)<30 ||
            std::abs(y-2405+(x-927)*.5934f)<30) continue;

        const auto id=panel.style==PortStreet::District::Docks ? Van : (seed+side)%3 ? Compact : Sedan;
        const auto p=PortIsland::Point(x,y,panel.eastWest ? .065f : .035f);
        const float yaw=panel.eastWest ? side*DirectX::XM_PIDIV2 : side>0 ? 0.f : DirectX::XM_PI;
        city.objects.push_back({id,p,{1,1,1},yaw});
    }
}
}

void PortCityLayout::AppendDistrictStreets(const PortIsland::Plan& plan)
{
    std::vector<Strip> visible;
    auto add = [&](const HarborIsland::Part& p)
    {
        if (!PortStreet::IsGridSurface(p) || p.material!=HarborIsland::Material::Road) return;
        // The height distinguishes the two axes even on short clipped remnants.
        const bool along=p.center.y+p.half.y>.05f;
        const float x=p.center.z+2000, y=p.center.x+1400;
        const float mid=along ? x : y, length=along ? p.half.z : p.half.x;
        visible.push_back({along ? y : x,mid-length,mid+length,along ? p.half.x : p.half.z,along});
    };
    for (size_t i=0; i<plan.parts.size(); ++i)
        if (!replaced[i]) add(plan.parts[i]);
    for (const auto& p : pavement) add(p);
    for (const auto& road : visible) Tile(streets,road,visible);
    for (const auto& panel : streets) ParkAtCurb(*this,panel);
}
