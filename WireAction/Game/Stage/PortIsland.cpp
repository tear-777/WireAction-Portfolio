#include "PortIsland.h"
#include <cmath>
#include <iterator>

namespace PortIsland
{
using HarborIsland::Material;
using HarborIsland::Part;
using DirectX::XMFLOAT3;

void Beam(std::vector<Part>& parts, Material material, XMFLOAT3 a, XMFLOAT3 b, float radius)
{
    const XMFLOAT3 d{b.x-a.x,b.y-a.y,b.z-a.z};
    parts.push_back({{(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f},
                     {std::abs(d.x)*.5f+radius,std::abs(d.y)*.5f+radius,std::abs(d.z)*.5f+radius},
                     material,0,HarborIsland::Shape::Beam,false,d});
}

namespace
{
struct Crossing
{
    float east, deck, width, top;
    bool bay = false;
    float Center() const { return bay ? 1470.f : River(east); }
    float Span() const { return bay ? 800.f : ChannelWidth(east) + 78.f; }
};
constexpr Crossing bridges[]{
    {MajorX[0],32,32,78}, {MajorX[1],24,23,52}, {MajorX[2],21,32,62},
    {MajorX[3],19,25,34}, {MajorX[4],27,28,66}, {MajorX[5],46,38,145,true}
};

void AppendBridge(std::vector<Part>& parts, const Crossing& site)
{
    const float x = site.east, y = site.Center(), span = site.Span();
    const float h = site.deck, w = site.width, road = h + HarborIsland::Bridge::deckHalfHeight;
    // Keep a single unbroken collider. An interior seam is interpreted as a second bridge lip.
    Box(parts,Material::Steel,x,y,h-HarborIsland::Bridge::deckHalfHeight,w,span,
        2*HarborIsland::Bridge::deckHalfHeight,Solid,false,true);
    Box(parts,Material::Road,x,y,road,w-2,span,.04f);
    for (float sign : {-1.f,1.f}) {
        const float edge = x + sign*(w*.5f-.6f);
        Box(parts,Material::Copper,edge,y,road,.85f,span,.86f);
        Box(parts,Material::Paint,x+sign*(w*.5f-2),y,road+.04f,.24f,span,.03f,0,true);
        const float half = span * (site.bay ? .24f : .32f);
        const float rise = site.top - road;
        const auto cable = [&](float u) {
            const float arch = site.bay ? .18f+.82f*u*u : 1.f-.68f*u*u;
            return Point(edge,y+u*half,road+rise*arch);
        };
        for (int i = -12; i <= 12; ++i) {
            const auto a = cable(i/12.f);
            if (i < 12) Beam(parts,Material::Copper,a,cable((i+1)/12.f),site.bay ? .72f : .48f);
            if (std::abs(i) != 12)
                Box(parts,Material::Steel,edge,a.x+1400.f,road,.24f,.24f,a.y-road);
        }
        for (float side : {-1.f,1.f}) {
            const float pier = y+side*half, top = cable(side).y;
            Box(parts,Material::Copper,edge,pier,-4,3,3,top+4,Solid);
            Box(parts,Material::Stone,edge,pier,-4,5,5,5,Solid);
            Box(parts,Material::Light,edge,pier,top,3.05f,3.05f,.8f);
            if (site.bay) {
                Beam(parts, Material::Copper,cable(side),Point(edge,y+side*span*.48f,road),.65f);
                for (float fraction : {.08f,.41f})
                    Box(parts,Material::Stone,edge,y+side*span*fraction,-4,3,3,h+3,Solid);
            }
        }
        // The banks sit below the road. Use the same climbable treads as the race island.
        const int steps = static_cast<int>(std::ceil(road/.6f));
        constexpr float tread = 1.16f;
        constexpr auto stairs = ToCollisionMask(CollisionLayer::World) | ToCollisionMask(CollisionLayer::StairTread);
        for (int i=0;i<steps;++i)
            Box(parts,Material::Stone,x,y+sign*(span*.5f+(i+.5f)*tread),0,
                w-2,tread,road*(steps-i)/steps,stairs);
    }
    if (site.bay)
        for (float pos=y-span*.5f+15;pos<y+span*.5f;pos+=70)
            for (float side : {-1.f,1.f})
                Box(parts,Material::Steel,x+side*(w*.5f-2),pos,road,1,1,13,Solid);
}

void AppendWestWalkway(std::vector<Part>& parts)
{
    // A narrow rooftop link at the west end keeps the street below open for ground starts.
    Box(parts,Material::Steel,640,710,90,20,46,3,Solid);
    for (float side : {-1.f,1.f}) {
        Box(parts,Material::Glass,640,710+side*20,0,18,6,90,Solid);
        Box(parts,Material::Copper,640,710+side*20,86,19,7,4);
        Box(parts,Material::Paint,645,710+side*3,93,.22f,4,.015f);
    }
}
}

bool NearBridge(const XMFLOAT3& position)
{
    for (const auto& site : bridges)
        if (std::abs(position.z-(site.east-2000.f)) < 75.f + site.width*.5f &&
            std::abs(position.x-(site.Center()-1400.f)) < site.Span()*.5f)
            return true;
    return false;
}

const Plan& CityPlan()
{
    static const auto plan = [] {
        Plan result;
        AppendTerrain(result);
        AppendBuildings(result);
        unsigned index = 0;
        for (const auto& site : bridges)
        {
            const auto start = result.parts.size();
            AppendBridge(result.parts, site);
            result.Record(SiteKind::Bridge, start, site.east, site.Center(), index++);
        }
        AppendWestWalkway(result.parts);
        return result;
    }();
    return plan;
}

std::span<const Part> Layout()
{
    return CityPlan().parts;
}
}
