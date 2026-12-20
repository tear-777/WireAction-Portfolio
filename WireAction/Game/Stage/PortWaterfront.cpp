#include "PortCityLayout.h"
#include "HarborGeometry.h"
#include <algorithm>
#include <cmath>

namespace
{
using namespace CityModel;
using PortIsland::PlanPoint;
using Waterfront::Section;
using DirectX::XMFLOAT3;
constexpr float walkway=14, deck=.18f;
constexpr float pierTop=HarborIsland::WaterSurfaceY+.68f;
constexpr float rampLength=10;

XMFLOAT3 Mix(XMFLOAT3 a, XMFLOAT3 b, float t)
{
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t)};
}

Section::End Corner(PlanPoint a,PlanPoint p,PlanPoint b)
{
    // The outline runs clockwise in east/south coordinates. Cover the original
    // 8 m terrain strips only by as much as they can jut out across the normal.
    const float length=std::hypot(b.south-a.south,b.east-a.east);
    const float nx=(b.east-a.east)/length,nz=(a.south-b.south)/length;
    const float apron=.48f+4*std::abs(nz);
    auto at=[&](float d){return PortIsland::Point(p.east+nz*d,p.south+nx*d,deck);};
    return {at(-apron),at(walkway-apron),0};
}

bool DockArea(float x,float y)
{
    // The North Marina sits below the beacon. The south shore faces the wheel.
    // Keep the middle of the bay and the suspension bridge clear for flying.
    return (x>3400 && x<3710 && y>1065 && y<1220) ||
           (x>3390 && x<3620 && y>1770 && y<1960) ||
           (x>2840 && x<3060 && y>1030 && y<1220);
}

void Furnish(PortCityLayout& city,Section& strip,int index,float& lastDock)
{
    const auto& a=strip.a.rim;
    const auto& b=strip.b.rim;
    const float length=strip.b.station-strip.a.station;
    if(length<10) return;
    const auto mid=Mix(a,b,.5f);
    const float nx=(b.z-a.z)/length,nz=(a.x-b.x)/length;
    const float yaw=std::atan2(nx,nz);
    const float x=mid.z+2000, y=mid.x+1400;
    const auto put=[&](Id id,float back,float side,float h,float size=1.f){
        const XMFLOAT3 p{mid.x+nx*back-nz*side,h,mid.z+nz*back+nx*side};
        city.objects.push_back({id,p,{size,size,size},yaw});
    };
    if (DockArea(x,y) && strip.a.station-lastDock>54)
    {
        lastDock=strip.a.station;
        strip.landing=true;
        const float station=-(rampLength+12);
        put(FingerPier,station,0,HarborIsland::WaterSurfaceY);
        put(Banner,3,-3.3f,deck);
        return;
    }
    // The through path occupies metres 4 to 8. Furniture faces out to sea.
    if (x>3095 && x<3345 && y>940 && y<2020) return;
    if(index%3==0) put(Banner,2.15f,0,deck,.84f);
    if (x>2640 && index%5==2 && length>15) put(Shade,10.5f,0,deck,.93f);
    else if(index%4==0 && length>14) put(Landscape,10.75f,0,deck,.8f);
    else if(index%3==1) put(GardenSeat,10,0,deck);
    else if(index%7==0) put(Elm,11,0,deck,.92f);
}
}

void PortCityLayout::AppendWaterfront()
{
    const auto ring=PortIsland::Shoreline();
    const auto count=ring.size();
    auto corner=[&](size_t i){
        return Corner(ring[(i+count-1)%count],ring[i],ring[(i+1)%count]);
    };
    auto start=corner(0);
    float station=0,lastDock=-100;
    for(size_t i=0;i<count;++i)
    {
        const auto end=corner((i+1)%count);
        const float length=std::hypot(end.rim.x-start.rim.x,end.rim.z-start.rim.z);
        const int pieces=(std::max)(1,int(std::round(length/18)));
        Section::End a=start;
        a.station=station;
        for(int j=1;j<=pieces;++j)
        {
            const float t=float(j)/pieces;
            const Section::End b{Mix(start.rim,end.rim,t),Mix(start.inland,end.inland,t),station+length*t};
            const float x=(a.rim.z+b.rim.z)*.5f+2000, y=(a.rim.x+b.rim.x)*.5f+1400;
            const bool river=x<2580 && std::abs(y-PortIsland::River(x))<PortIsland::ChannelWidth(x)*.5f+18;
            const bool cranes=y>1920 && x>248 && x<566;
            if(!river && !cranes)
            {
                Section strip{a,b,false};
                Furnish(*this,strip,int(coast.size()),lastDock);
                coast.push_back(strip);
            }
            a=b;
        }
        station+=length;
        start=end;
    }
}

void HarborIsland::AppendSeawall(CityGeometry::Geometry& surface,CityGeometry::Geometry& detail,
                                 const Waterfront::Section& section)
{
    using Mesh=CityGeometry::Geometry;
    const auto& a=section.a;
    const auto& b=section.b;
    const float length=b.station-a.station;
    auto at=[&](float along,float back,float h)
    {
        const auto p=Mix(a.rim,b.rim,along);
        // The ramp uses the exact segment normal so it meets the floating
        // pier. Only the inland pavement follows the averaged corner normals.
        if (back<0) return XMFLOAT3{p.x+back*(b.rim.z-a.rim.z)/length,
                                    h,p.z-back*(b.rim.x-a.rim.x)/length};
        const auto q=Mix(a.inland,b.inland,along);
        auto v=Mix(p,q,back/walkway);
        v.y=h;
        return v;
    };
    // One continuous strip for both the retaining wall and its paving. UVs
    // are measured in metres along the coast so the plank joints never reset.
    auto face=[&](Mesh& mesh,float from,float to,float u,float h,float v,float k,float style)
    {
        const auto first=static_cast<unsigned>(mesh.vertices.size());
        auto vertex=[&](float t,float offset,float y) {
            const auto p=at(t,offset,y);
            mesh.vertices.push_back({p.x,p.y,p.z,a.station+length*t,offset,style,21});
        };
        vertex(from,u,h); vertex(to,u,h); vertex(to,v,k); vertex(from,v,k);
        for(unsigned i : {0u,1u,2u,0u,2u,3u}) mesh.indices.push_back(first+i);
    };
    face(surface,0,1,0,WaterSurfaceY-.56f,0,deck,0);
    face(surface,0,1,0,deck,walkway,deck,1);
    face(surface,0,1,walkway,deck,walkway,-.15f,0);
    auto rails=[&](float left,float right) {
        const int posts=(std::max)(1,int(std::round(length*(right-left)/3.5f)));
        for(int i=0;i<=posts;++i)
        {
            if(i==posts && right==1) break;
            const auto foot=at(std::lerp(left,right,float(i)/posts),.64f,.76f);
            CityGeometry::Box(detail,foot,{.094f,.60f,.094f},{.16f,.27f,.31f,8});
        }
        for(float y : {.58f,.91f,1.25f})
        {
            face(detail,left,right,.58f,y,.58f,y+.08f,2);
            face(detail,left,right,.7f,y+.08f,.7f,y,2);
            face(detail,left,right,.58f,y+.08f,.7f,y+.08f,2);
        }
    };
    if(!section.landing) { rails(0,1); return; }
    const float half=1.76f/length;
    rails(0,.5f-half);
    rails(.5f+half,1);
    face(surface,.5f-half,.5f+half,-rampLength,pierTop,0,deck,3);
    std::vector<Part> beams;
    beams.reserve(4);
    for(float t : {.5f-half,.5f+half})
    {
        // The gangway is a separate visual connection down to the floating pier.
        const auto low=at(t,-rampLength,pierTop);
        const auto high=at(t,0,deck);
        for(float h : {0.f,.95f})
        {
            PortIsland::Beam(beams,Material::Steel,{low.x,low.y+h,low.z},{high.x,high.y+h,high.z},.085f);
        }
        for(int k=0;k<=4;++k)
        {
            auto p=Mix(low,high,.25f*k);
            p.y+=.46f;
            CityGeometry::Box(surface,p,{.06f,.5f,.06f},{.16f,.27f,.31f,8});
        }
    }
    for (const auto& beam : beams) AppendGeometry(surface,beam);
}
