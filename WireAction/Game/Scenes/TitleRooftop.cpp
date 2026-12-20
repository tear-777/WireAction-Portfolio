#include "TitleRooftop.h"
#include "TitleCity.h"
#include "../Stage/CityGeometry.h"
#include <cmath>

using namespace DirectX;
using CityGeometry::Box;
using CityGeometry::Geometry;

namespace
{
    // The title mesh is opaque. CityPS uses alpha 2 for the deck, 3 for paint,
    // 4 for brushed metal and 5 for amber markings. Windows stay below 1.
    constexpr XMFLOAT4 dark{.060f,.122f,.176f,3}, steel{.137f,.313f,.404f,3};
    constexpr XMFLOAT4 edge{.245f,.468f,.574f,3}, rim{.56f,.77f,.84f,3};
    constexpr XMFLOAT4 housing{.805f,.804f,.798f,3}, trim{.460f,.520f,.58f,3};
    constexpr XMFLOAT4 metal{.74f,.79f,.86f,4}, yellow{1.f,.64f,.04f,5};
    constexpr float floorY=TitleCity::roofEdge.y;

    // Join successive cross-sections in the static city buffer, including curved pipes.
    void Section(Geometry& g, FXMVECTOR center, FXMVECTOR u, FXMVECTOR v,
                 XMFLOAT4 color, unsigned sides, bool join)
    {
        const auto start=static_cast<unsigned>(g.vertices.size());
        for(unsigned i=0;i<sides;++i) {
            const float angle=XM_2PI*i/sides;
            XMFLOAT3 p;
            XMStoreFloat3(&p,center+u*std::cos(angle)+v*std::sin(angle));
            g.vertices.push_back({p.x,p.y,p.z,color.x,color.y,color.z,color.w});
            if(join) {
                const unsigned a=start+i,b=start+(i+1)%sides;
                g.indices.insert(g.indices.end(),{a-sides,b-sides,b,a-sides,b,a});
            }
        }
    }

    void Cylinder(Geometry& g, XMFLOAT3 from, XMFLOAT3 to, float radius, XMFLOAT4 color, unsigned sides=12)
    {
        const auto a=XMLoadFloat3(&from), b=XMLoadFloat3(&to);
        const auto axis=XMVector3Normalize(b-a);
        const auto up=std::abs(XMVectorGetY(axis))>.9f ? g_XMIdentityR0 : g_XMIdentityR1;
        const auto u=XMVector3Normalize(XMVector3Cross(up,axis))*radius, v=XMVector3Cross(axis,u);
        const auto first=static_cast<unsigned>(g.vertices.size()),last=first+sides;
        Section(g,a,u,v,color,sides,false);
        Section(g,b,u,v,color,sides,true);
        for(unsigned i=1;i+1<sides;++i)
            g.indices.insert(g.indices.end(),{first,first+i+1,first+i,last,last+i,last+i+1});
    }

    void Bend(Geometry& g, XMFLOAT3 center, FXMVECTOR start, FXMVECTOR tangent,
              float radius, float tube, float angle, unsigned segments, XMFLOAT4 color)
    {
        const auto c=XMLoadFloat3(&center), across=XMVector3Cross(tangent,start)*tube;
        for(unsigned i=0;i<=segments;++i) {
            const float a=angle*i/segments;
            const auto out=start*std::cos(a)+tangent*std::sin(a);
            Section(g,c+out*radius,out*tube,across,color,10,i!=0);
        }
    }

    void Bolt(Geometry& g, float x, float y, float z)
    {
        Cylinder(g,{x,y,z+.002f},{x,y,z-.004f},.0115f,dark,10);
        Cylinder(g,{x,y,z-.003f},{x,y,z-.013f},.0086f,metal,6);
    }

    void Anchor(Geometry& g, XMFLOAT3 p)
    {
        // The top of the eye meets the plate. LaunchContact targets its lower rim.
        const auto [x,y,z]=p;
        Box(g,{x,y+.013f,z-.056f},{.113f,.028f,.078f},dark);
        Box(g,{x,y+.019f,z-.137f},{.099f,.020f,.007f},steel);
        for(float side:{-1.f,1.f}) Bolt(g,x+side*.081f,y+.019f,z-.144f);
        Box(g,{x,y+.002f,z-.106f},{.055f,.017f,.044f},edge);
        Box(g,{x,y+.003f,z-.152f},{.043f,.010f,.003f},yellow);
        Cylinder(g,{x,y+.013f,z},{x,y-.013f,z},.022f,metal);
        Bend(g,{x,y-TitleCity::eyeRadius,z},g_XMIdentityR0,g_XMIdentityR1,
            TitleCity::eyeRadius,TitleCity::eyeTube,XM_2PI,28,metal);
    }

    void Gantry(Geometry& g)
    {
        const auto [x,y,z]=TitleCity::roofBeam;
        // Recess the web between the flanges. Keep the clear span over the actor.
        const float left=x-2.50f, right=x+1.054f, mid=(left+right)*.5f, half=(right-left)*.5f;
        Box(g,{mid,y+.027f,z},{half,.074f,.016f},steel);
        for(float sign:{-1.f,1.f}) {
            const float flange=y+.027f+sign*.079f;
            Box(g,{mid,flange,z},{half,.008f,.086f},edge);
            Box(g,{mid,flange+.004f,z-.086f},{half,.002f,.002f},rim);
            Box(g,{mid,flange-.008f,z-.081f},{half,.0015f,.004f},metal);
        }
        Box(g,{mid,y+.084f,z-.017f},{half,.013f,.002f},dark);
        for(auto anchor : TitleCity::launchAnchors) {
            Box(g,{anchor.x,y+.026f,z-.025f},{.098f,.070f,.012f},edge);
            for(float dx:{-.072f,.072f})
                for(float dy:{-.046f,.046f}) Bolt(g,anchor.x+dx,y+.026f+dy,z-.037f);
            Anchor(g,anchor);
        }
        for(float post:{left,right}) {
            const float h=(y+.114f-floorY)*.5f;
            Box(g,{post,floorY+h,z},{.049f,h,.094f},steel);
            Box(g,{post,floorY+h,z-.096f},{.058f,h,.007f},edge);
            Box(g,{post-.051f,floorY+h,z-.105f},{.003f,h,.003f},rim);
            Box(g,{post-.049f,floorY+h,z-.073f},{.002f,h,.004f},edge);
            Box(g,{post,y-.05f,z-.108f},{.050f,.144f,.009f},steel);
            Box(g,{post,floorY+.424f,z-.108f},{.050f,.062f,.009f},steel);
            for(float height:{y+.052f,y-.016f,y-.157f,floorY+.452f}) Bolt(g,post,height,z-.117f);
            Box(g,{post,floorY+.156f,z},{.137f,.156f,.17f},trim);
            Box(g,{post,floorY+.319f,z},{.131f,.011f,.157f},yellow);
            Box(g,{post,floorY+.344f,z},{.128f,.019f,.154f},dark);
            for(float side:{-1.f,1.f})
                Cylinder(g,{post+side*.094f,floorY+.36f,z-.11f},{post+side*.094f,floorY+.38f,z-.11f},.016f,metal,6);
        }
    }

    void Deck(Geometry& g)
    {
        Box(g,{3,floorY-.14f,-5},{6,.14f,5},{.894f,.769f,.716f,2});
        Box(g,{3,13.60f,.015f},{6,.074f,.05f},trim);
        // The lip and its paired safety stripes are behind the landing toes.
        Box(g,{3,floorY+.033f,-.044f},{6,.033f,.044f},dark);
        Box(g,{3,floorY+.068f,-.044f},{6,.003f,.046f},metal);
        for(float x:{1.54f,3.12f,5.25f}) {
            for(float offset:{-.046f,.046f}) {
                const auto first=g.vertices.size();
                Box(g,{x+offset,floorY+.032f,-.09f},{.033f,.031f,.003f},yellow);
                for(size_t i=first;i<g.vertices.size();++i)
                    g.vertices[i].x+=(g.vertices[i].y-floorY)*.72f;
            }
        }
        // Drain with a dark recess and narrow ribs, flush beside the launch path.
        Box(g,{5.25f,floorY+.002f,-1.16f},{.064f,.002f,.39f},trim);
        Box(g,{5.25f,floorY+.004f,-1.16f},{.055f,.001f,.375f},dark);
        for(int i=-2;i<=2;++i)
            Box(g,{5.25f+i*.021f,floorY+.006f,-1.16f},{.003f,.001f,.375f},trim);
    }

    void SideRail(Geometry& g, float x)
    {
        Box(g,{x,floorY+.046f,-1.38f},{.078f,.046f,1.345f},trim);
        for(float z:{-.115f,-1.36f,-2.62f}) {
            Box(g,{x,floorY+.11f,z},{.060f,.023f,.056f},dark);
            Cylinder(g,{x,floorY+.12f,z},{x,floorY+.77f,z},.020f,steel);
            Cylinder(g,{x,floorY+.745f,z},{x,floorY+.786f,z},.028f,edge);
        }
        for(float h:{.32f,.53f,.756f})
            Cylinder(g,{x,floorY+h,-2.64f},{x,floorY+h,-.105f},h>.7f?.020f:.013f,metal);
    }

    void CoolingUnit(Geometry& g)
    {
        const auto& c=TitleRooftop::condenser;
        const float x=c.center.x, y=c.center.y, z=c.center.z;
        const float front=z-c.halfSize.z, top=y+c.halfSize.y;
        for(float side:{-1.f,1.f}) {
            Box(g,{x+side*.207f,floorY+.04f,z},{.054f,.04f,.262f},trim);
            Box(g,{x+side*.207f,floorY+.09f,z},{.043f,.015f,.217f},dark);
        }
        Box(g,{x,y,z},{c.halfSize.x,c.halfSize.y,c.halfSize.z},housing);
        Box(g,{x,top+.006f,z},{.302f,.012f,.234f},housing);
        Box(g,{x,top-.011f,z},{.295f,.005f,.229f},trim);
        Box(g,{x,y,front-.004f},{.248f,.192f,.006f},dark);
        Box(g,{x-.292f,y,z},{.004f,.192f,.176f},dark);
        for(int i=-6;i<=6;++i) {
            Box(g,{x,y+i*.029f,front-.014f},{.246f,.006f,.007f},trim);
            Box(g,{x-.299f,y+i*.029f,z},{.004f,.006f,.174f},trim);
        }
        // Round fan cage on the lid.
        Cylinder(g,{x,top+.017f,z},{x,top+.035f,z},.207f,dark,32);
        for(float r:{.074f,.118f,.16f,.20f})
            Bend(g,{x,top+.041f,z},g_XMIdentityR0,g_XMIdentityR2,r,.005f,XM_2PI,28,metal);
        for(int i=0;i<4;++i) {
            const float dx=.202f*std::cos(i*XM_PIDIV4),dz=.202f*std::sin(i*XM_PIDIV4);
            Cylinder(g,{x-dx,top+.039f,z-dz},{x+dx,top+.039f,z+dz},.005f,trim,6);
        }
        Cylinder(g,{x,top+.034f,z},{x,top+.052f,z},.045f,metal);
        // Two return pipes run clear of the outstretched arm, then bend into the floor.
        for(float dx:{-.127f,.002f}) {
            const float px=x+dx, elbow=front-.43f;
            Cylinder(g,{px,y,front},{px,y,front-.066f},.068f,dark);
            Cylinder(g,{px,y,front-.039f},{px,y,front-.08f},.059f,metal);
            Cylinder(g,{px,y,front-.08f},{px,y,elbow},.041f,metal,10);
            Cylinder(g,{px,y,elbow+.05f},{px,y,elbow+.03f},.047f,steel);
            Bend(g,{px,y-.108f,elbow},g_XMIdentityR1,-g_XMIdentityR2,.108f,.041f,XM_PIDIV2,8,metal);
            Cylinder(g,{px,y-.108f,elbow-.108f},{px,floorY+.02f,elbow-.108f},.041f,metal,10);
            Cylinder(g,{px,floorY+.044f,elbow-.108f},{px,floorY+.091f,elbow-.108f},.052f,steel);
            Box(g,{px,floorY+.026f,elbow-.108f},{.061f,.026f,.068f},dark);
        }
    }
}

void TitleRooftop::AppendGeometry(CityGeometry::Geometry& g)
{
    Deck(g);
    SideRail(g,.57f);
    SideRail(g,6.22f);
    CoolingUnit(g);
    Gantry(g);
}
