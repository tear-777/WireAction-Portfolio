#include "PortCityLayout.h"
#include <algorithm>
#include <cmath>

namespace
{
using namespace CityModel;
using PortIsland::Point;
using PortIsland::SiteKind;
using PortStreet::District;
using HarborIsland::Material;
using DirectX::XM_PI;
using DirectX::XM_PIDIV2;
using DirectX::XMFLOAT3;

struct Footprint
{
    float east, south, halfWidth, halfDepth;
};

struct Frontage
{
    Id paving, store;
};

Frontage StreetFront(District style, int phase)
{
    switch (style)
    {
    case District::OldTown: return {OldWalk,phase==4 ? Books : phase%2 ? Baker : Florist};
    case District::Docks: return {DockWalk,Garage};
    case District::Bay: return {BayWalk,phase==2 ? Outfitter : phase==5 ? Coffee : Surf};
    default: return {Footpath,phase==4 ? Coffee : Metro};
    }
}

// Decoration is entirely visual. Reserve space around the playable masts, stairs,
// tree trunks and wall faces before laying out either bank.
class Streetscape
{
public:
    Streetscape(PortCityLayout& target, const PortIsland::Plan& plan) : city(target)
    {
        for (const auto& p : plan.parts)
        {
            if (p.center.y - p.half.y > 9 || p.center.y + p.half.y < .4f) continue;
            if (!p.layers && p.material != Material::Bark) continue;
            const float extra = p.material == Material::Bark ? 2.7f : .65f;
            occupied.push_back({p.center.z + 2000, p.center.x + 1400, p.half.z+extra, p.half.x+extra});
        }
    }

    void Lakeside()
    {
        // Pond and paved rim follow the two ellipses in AppendParkAndPlaza.
        // Keep the north/south promenade and the transverse cycle path clear.
        Put(LakeHouse,2110,952,.15f,-XM_PIDIV2);
        for (int i=0;i<28;++i)
        {
            if (i%7==0 || i==20 || i==22 || i==5 || i==12) continue;
            const float a=DirectX::XM_2PI*i/28;
            const float dx=std::cos(a),dy=std::sin(a);
            const float yaw=std::atan2(dy*53,dx*84);
            const float scale=.68f+.10f*(i%4);
            Put(Reeds,2110+53*dx,1042+84*dy,.20f,yaw,{scale,scale,scale});
        }
        for (int degrees : {30,45,75,105,135,165,195,225,255,285,300,315})
        {
            const float a=DirectX::XM_PI*degrees/180;
            const float dx=std::cos(a),dy=std::sin(a);
            const float x=2110+69*dx, y=1042+96*dy;
            if (Available(x,y,4.6f,4.6f))
                Put(Willow,x,y,.118f,a,{1,1+.11f*std::cos(5*a),1});
        }
        for(float side : {-1.f,1.f})
        {
            Put(Banner,2110+side*14,953,.18f,-XM_PIDIV2);
            Put(GardenSeat,2110+side*17,1127,.18f,side*.48f+XM_PIDIV2);
            Put(Arbor,2202+side*31,912,.17f,side<0 ? XM_PI : 0.f);
            for (float row : {-1.f,1.f})
            {
                Put(Landscape,2202+side*23,912+row*23,.17f,std::atan2(row,side));
                Put(Banner,2202+side*11,912+row*33,.17f,row*XM_PIDIV2);
            }
        }
        Put(Fountain,2202,942,.17f,0);
        Put(Arbor,2110,1131,.18f,XM_PIDIV2);
        // Mark the approaches without putting lights in the through paths.
        for (float y : {772.f,807.f,846.f,977.f,1030.f,1080.f,1128.f,1168.f})
            for (float side : {-1.f,1.f})
            {
                const float x=2184+side*10;
                if (Available(x,y,2,2)) Put(Banner,x,y,.12f,side<0 ? XM_PI : 0.f);
            }
        for (float x : {2010.f,2041.f,2096.f,2136.f,2253.f,2284.f,2325.f,2353.f})
            for (float y : {770.f,1161.f})
                if (Available(x,y,8,4)) Put(Landscape,x,y,.119f,y>900 ? XM_PIDIV2 : -XM_PIDIV2);
    }

    void NeighbourhoodGardens(const PortIsland::Plan& plan)
    {
        // The other planted blocks contain randomly placed trees with colliders.
        // Fit a path into the widest clear strip near the centre of each lawn.
        for (const auto& p : plan.parts)
        {
            if (p.material!=Material::Leaf || p.shape!=HarborIsland::Shape::Box ||
                p.half.z<25 || p.half.x<25 || p.half.z>150) continue;
            const float x=p.center.z+2000,y=p.center.x+1400;
            const bool along=p.half.z>p.half.x;
            const float length=along ? p.half.z : p.half.x;
            const float yaw=along ? XM_PIDIV2 : 0.f;
            for (float offset : {0.f,7.f,-7.f,14.f,-14.f,21.f,-21.f})
            {
                const float e=x+(along ? 0 : offset),s=y+(along ? offset : 0);
                if(!Available(e,s,along ? length : 2.2f,along ? 2.2f : length)) continue;
                const int n=int(std::ceil(length/8));
                const float step=2*length/n;
                for(int i=0;i<n;++i)
                {
                    const float rel=step*(i+.5f)-length;
                    const float px=e+(along ? rel : 0),py=s+(along ? 0 : rel);
                    Put(Footpath,px,py,.105f,yaw,{step/12,1,1.07f});
                    const float dir=i%2 ? 1.f : -1.f;
                    const float u=px+(along ? 0 : dir*5.5f),v=py+(along ? dir*5.5f : 0);
                    if (!Available(u,v,along ? 7 : 3,along ? 3 : 7)) continue;
                    Put(i==n/2 ? Arbor : i%3 ? GardenSeat : Banner,u,v,.119f,
                        dir>0 ? yaw : yaw+XM_PI);
                }
                break;
            }
        }
    }

    void MarinaSquares()
    {
        auto stall=[&](float x,float y,float yaw)
        {
            Put(BayWalk,x,y,0,yaw,{1,1,1.85f});
            Put(QuayKiosk,x,y,.104f,yaw);
        };
        // Two forecourts on the bay's north and south banks. The gaps between
        // them line up with the streets that run towards the water.
        for (float side : {-1.f,1.f})
        {
            const float x=side<0 ? 3433 : 3570;
            const float y=side<0 ? 1944 : 1950;
            Put(Fountain,x,y,0,0,{1.3f,1.3f,1.3f});
            for (int i=0;i<8;++i)
            {
                const float a=i*XM_PI*.25f;
                const float px=x+23*std::cos(a),py=y+23*std::sin(a);
                if (Available(px,py,6,6))
                    Put(i%2 ? Banner : GardenSeat,px,py,0,a);
            }
            for (float sign : {-1.f,1.f})
            {
                const float px=x+sign*22;
                if(Available(px,y-32,8,4)) Put(Shade,px,y-32,0,XM_PIDIV2);
                if (Available(px,y+34,7,4)) Put(Cafe,px,y+34,0,XM_PIDIV2);
                for(float r : {-1.f,1.f})
                {
                    const float ex=x+sign*27,sy=y+18*r;
                    if(Available(ex,sy,5,5)) Put(Elm,ex,sy,0,r);
                }
            }
        }
        // A strip of smaller stalls occupies the narrow edge across from the wheel.
        for(float x : {3418.f,3441.f,3464.f,3505.f,3531.f,3557.f,3583.f,3629.f,3655.f,3681.f})
        {
            const float y=x<3485 ? 1146.f : 1155.f;
            if(x==3441 || x==3531 || x==3655) stall(x,y,-XM_PIDIV2);
            else Put(Landscape,x,y,0,-XM_PIDIV2);
            if(x>=3485) Put(Elm,x-7,y-10,0,x);
        }
        for(float x : {3397.f,3418.f,3441.f,3461.f,3551.f,3571.f,3590.f})
        {
            const float y=x<3485 ? 1903 : 1911;
            if(Available(x,y,7,4)) stall(x,y,XM_PIDIV2);
        }
    }

    void Plaza()
    {
        // Leave the north/south exit and the nine existing ground lights open.
        constexpr float east = 1435, south = 1490;
        Put(Compass,east,south,.20f,-XM_PIDIV2);
        for (float side : {-1.f,1.f})
        {
            const float towardSquare = side < 0 ? XM_PI : 0.f;
            const float x = east + 83*side;
            Put(Fountain,east+side*73,south,.123f,towardSquare);
            for (float offset : {-46.f,0.f,46.f})
            {
                Put(Pavilion,x,south+offset,.125f,towardSquare);
                for (float sign : {-1.f,1.f})
                {
                    Put(FestivalLamp,x-4*side,south+offset+sign*15,.125f,towardSquare);
                    const float treeX = x+13*side, treeY = south+offset+sign*10;
                    if (Available(treeX,treeY,3.2f,1.3f))
                        Put(PocketTree,treeX,treeY,.125f,towardSquare);
                }
            }
            for (float row : {-1.f,1.f})
            {
                const float y = south + row*76;
                for (float dx : {35.f,53.f,71.f})
                    Put(PlazaMarket,east+side*dx,y,.125f,row*XM_PIDIV2);
                Put(GardenSeat,x,south+row*23,.125f,towardSquare);
                for (float dx : {24.f,46.f,68.f,85.f})
                    Put(Elm,east+side*dx,y+row*6,.125f,dx,{1.18f,1.21f,1.18f});
                // The market terraces end before the north/south wire route.
                Put(Landscape,east+side*63,south+row*57,.122f,row*XM_PIDIV2);
            }
            // A broken circular avenue frames the mosaic without covering it.
            for (int i=-3; i<=3; ++i)
            {
                const float a = i * .31f;
                const float dx = side * std::cos(a), dy = std::sin(a);
                const float yaw = std::atan2(dy,dx);
                if (!i) Put(Arbor,east+46*dx,south,.166f,yaw);
                else Put(i%2 ? PocketTree : GardenSeat,east+48*dx,south+48*dy,.166f,yaw);
                Put(i%2 ? Banner : FestivalLamp,east+55*dx,south+55*dy,.145f,yaw);
            }
        }
    }

    void MarketGardens()
    {
        // Use the outside of the market for people arriving from the bridge.
        // The centre stays open, including the low exit toward the viaduct.
        for (float side : {-1.f,1.f})
        {
            const float x = 1435 + side*67;
            for (float y : {1396.f,1598.f})
            {
                const float yaw = y<1490 ? XM_PIDIV2 : -XM_PIDIV2;
                for (int bay=-2; bay<=2; ++bay)
                {
                    const float at=x+bay*16;
                    if (!Available(at,y,8,6)) continue;
                    Put(OldWalk,at,y,0,yaw,{16.f/12,1,3});
                    if (bay==0) Put(QuayKiosk,at,y,.104f,yaw);
                    else if (std::abs(bay)==1) Put(Landscape,at,y,.104f,yaw,{.91f,1,.98f});
                    else Put(Elm,at,y,.104f,yaw,{1.22f,1.22f,1.22f});
                }
            }
        }
    }

    void ClockCourt()
    {
        // The avenue runs along the west of the clock tower. Keep its doorway,
        // the crossing under the viaduct and the full road width unobstructed.
        constexpr float x=1503, y=1806;
        for (float side : {-1.f,1.f})
        {
            const float angle = side < 0 ? 0.f : XM_PI;
            for (float offset : {-33.f,-14.f,14.f,33.f})
            {
                Put(PocketTree,x+side*40,y+offset,0,angle);
                Put(FestivalLamp,x+side*42,y+offset+5,0,angle);
            }
            for (float offset : {-16.f,16.f})
            {
                Put(Cafe,x+side*28,y+offset,0,angle);
                Put(GardenSeat,x+side*22,y+offset,0,angle);
            }
            for (float dx : {-30.f,-12.f,12.f,30.f})
                Put(Elm,x+dx,y+side*34,0,dx,{1.18f,1.18f,1.18f});
            for (float dx : {-15.f,15.f})
                Put(side>0 ? Produce : GardenSeat,x+dx,y+side*25,0,-side*XM_PIDIV2);
            Put(side<0 ? Landscape : Arbor,x+side*30,y,0,angle);
            Put(Banner,x+side*23,y,0,angle);
            Put(Fountain,x,y+side*27,0,0,{.86f,.86f,.86f});
        }
    }

    void Promenades(const PortIsland::Plan& plan)
    {
        // PortTerrain samples each 8 m strip at its midpoint. Each quay spans
        // two strips. The ends follow the river itself, sharing the same vertices.
        for (float side : {-1.f,1.f})
        {
            const auto edge = [side](float x) {
                const float bank = PortIsland::River(x)+side*PortIsland::ChannelWidth(x)*.5f;
                const float slope = (PortIsland::River(x+4)-PortIsland::River(x-4))/8;
                return bank-side*(.45f+4*std::abs(slope));
            };
            for (int i=11; i<157; ++i)
            {
                const float x = 8 + 16.f*i;
                const float a = edge(x-8), b = edge(x+8);
                const float y = (a+b)*.5f, slope = (b-a)/16;
                if (!PortIsland::IsLand(x-4,a+4*slope+side*14) ||
                    !PortIsland::IsLand(x+4,b-4*slope+side*14)) continue;
                const float yaw = side*XM_PIDIV2;
                city.objects.push_back({QuayEdge, Point(x,y,0),{1,1,1},yaw,-slope});
                const bool lamp = (i%3)==0;
                const float sy = y+side*10.2f;
                const float angle = yaw + std::atan(slope);
                if (Available(x,sy,lamp ? 1.7f : 4.4f,lamp ? 1.7f : 1.9f+4*std::abs(slope)))
                    Put(lamp ? FestivalLamp : GardenSeat,x,sy,.18f,angle);

                // The inner row is set back from the walk. Keep street mouths
                // and the crossing into the plaza free of shopfronts.
                const float row = y+side*24;
                if (NearStreet(x,row) || !PortIsland::IsLand(x,row+side*8)) continue;
                // A second line of planted seats faces the water on the broad
                // central embankments. Leave room at both ends for the ramps.
                const float rear = y+side*35;
                if (x>=1270 && x<1690 && !NearStreet(x,rear) &&
                    Available(x,rear,7.7f,3.6f+7*std::abs(slope)))
                    Put(i%4==0 ? GardenSeat : Landscape,x,rear,0,angle,{.85f,1,.85f});
                if (i%6==1 && Available(x,row,7,4+6*std::abs(slope)))
                {
                    Put(BayWalk,x,row,0,angle,{1,1,1.85f});
                    Put(QuayKiosk,x,row,.104f,angle);
                    continue;
                }
                if (i%3==1)
                {
                    if (Available(x,row,8,3+7*std::abs(slope)))
                        Put(side<0 ? Cafe : Produce,x,row,0,angle);
                }
                else if (Available(x,row,4,4))
                    Put(Elm,x,row,0,angle,{1.25f,1.33f,1.25f});
            }
        }
        // The new retaining wall covers the old stepped steel cap.
        for (size_t i=0; i<plan.parts.size(); ++i)
        {
            const auto& p = plan.parts[i];
            if (p.material!=Material::Steel || p.half.z!=4 || p.half.x!=.9f || p.center.y>=0) continue;
            const float x = p.center.z+2000;
            if (x>=176 && x<2512) city.replaced[i]=true;
        }
    }

    void Frontages(const PortIsland::Plan& plan)
    {
        for (const auto& site : plan.sites)
        {
            if (site.kind!=SiteKind::Block && site.kind!=SiteKind::Gable &&
                site.kind!=SiteKind::Warehouse && site.kind!=SiteKind::Stepped &&
                site.kind!=SiteKind::TwinTower) continue;
            const float x = site.east, y = site.south;
            if ((x>390 && x<1335 && y>575 && y<870) ||
                (x>777 && x<940 && y>230 && y<925)) continue; // existing west street kit
            const auto half = plan.parts[site.begin].half;
            for (float sign : {-1.f,1.f})
            {
                for (float road : PortIsland::StreetsX)
                    Side(x,y,half.z,half.x,road,PortIsland::RoadWidthX(road),sign,true);
                for (float road : PortIsland::StreetsY)
                    Side(x,y,half.x,half.z,road,PortIsland::RoadWidthY(road),sign,false);
            }
        }
    }

private:
    PortCityLayout& city;
    std::vector<Footprint> occupied;

    void Put(Id id,float x,float y,float height,float yaw, XMFLOAT3 scale={1,1,1})
    {
        city.objects.push_back({id,Point(x,y,height),scale,yaw});
    }

    bool Available(float x,float y,float w,float d) const
    {
        for (const auto& f : occupied)
            if (std::abs(x-f.east)<w+f.halfWidth && std::abs(y-f.south)<d+f.halfDepth)
                return false;
        return true;
    }

    static bool NearStreet(float x,float y)
    {
        for (float at : PortIsland::StreetsX)
            if (std::abs(x-at)<PortIsland::RoadWidthX(at)*.5f+8) return true;
        for (float at : PortIsland::StreetsY)
            if (std::abs(y-at)<PortIsland::RoadWidthY(at)*.5f+6) return true;
        return false;
    }

    void Side(float x,float y,float normal,float along,float road,float width,float sign,bool northSouth)
    {
        const float gap = sign*(road-(northSouth ? x : y)) - width*.5f - normal;
        if (gap<1.8f || gap>6.f || along<9) return;
        const float depth = (std::min)(gap+(width>24 ? 3.95f : 2.18f),7.9f);
        const float edge = sign*(normal+depth*.5f);
        const float east = northSouth ? x+edge : x;
        const float south = northSouth ? y : y+edge;
        if (std::abs(south-PortIsland::River(east)) < .5f*PortIsland::ChannelWidth(east)+35) return;
        if (east>1319 && east<1550 && south>1395 && south<1593) return;
        const float yaw = northSouth ? (sign>0 ? XM_PI : 0.f) : -sign*XM_PIDIV2;
        const int count = (std::max)(1,int(std::round((2*along-2)/21)));
        const float step = (2*along-2)/count;
        const District style=PortStreet::Style(x,y);
        const bool historic=style==District::OldTown;
        const int phase = (int(x)*17+int(y)*11+int(road))%7;
        const auto front=StreetFront(style,phase);
        const bool market=historic && northSouth && road==1435 && y>1600 && y<1900;
        const int shopSlot=market ? 0 : phase%count;
        const bool retail=market || (style==District::City ? phase%3==1 : phase%3!=0);
        for (int k=0;k<count;++k)
        {
            const float at = (k+.5f-count*.5f)*step;
            const float px = northSouth ? east : east+at;
            const float py = northSouth ? south+at : south;
            if (!PortIsland::IsLand(px,py)) continue;
            Put(front.paving,px,py,0,yaw,{step/12,1,depth/4});
            // Recess the rear of the store into the facade. The display case
            // projects at most 2.65 m and must leave a walkable strip in front.
            if (retail && k==shopSlot && step>14 && depth>=4.3f)
            {
                const float shift=sign*(depth*.5f+.12f);
                const float sx=northSouth ? px-shift : px;
                const float sy=northSouth ? py : py-shift;
                const float cx=northSouth ? sx+sign*1.85f : sx;
                const float cy=northSouth ? sy : sy+sign*1.85f;
                if (Available(cx,cy,northSouth ? .92f : 6.1f,northSouth ? 6.1f : .92f))
                {
                    const Id shop=market ? (sign>0 ? Baker : Florist) : front.store;
                    if (shop>=Coffee && shop<=Books)
                        Put(shop,sx,sy,.104f,yaw,{.88f,.88f,.88f});
                    else Put(shop,sx,sy,.104f,yaw);
                    continue;
                }
            }
            // Shop bays, street furniture and trees are mutually exclusive.
            const int pattern=(phase+k)%5;
            if (pattern==4) continue;
            Id prop = PocketTree;
            if (pattern==1) prop=FestivalLamp;
            else if (depth>5.35f && step>14 && pattern!=0)
                prop=historic ? (pattern==2 ? Produce : Cafe) :
                     style==District::Docks ? Shelter : (pattern==2 ? Shelter : Cafe);
            const float w = prop==PocketTree ? 3.2f : prop==FestivalLamp ? 1.6f : 6.2f;
            const float d = prop==PocketTree ? 1.28f : prop==FestivalLamp ? .59f : 1.9f;
            if (!Available(px,py,northSouth ? d : w,northSouth ? w : d)) continue;
            Put(prop,px,py,.104f,yaw);
        }
    }
};
}

void PortCityLayout::AppendPublicSpaces(const PortIsland::Plan& plan)
{
    Streetscape street(*this,plan);
    street.Lakeside();
    street.NeighbourhoodGardens(plan);
    street.MarinaSquares();
    street.Plaza();
    street.MarketGardens();
    street.ClockCourt();
    street.Promenades(plan);
    street.Frontages(plan);
}
