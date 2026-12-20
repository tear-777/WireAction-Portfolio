#include "TitleCity.h"
#include "TitleBuildings.h"
#include "TitleRooftop.h"
#include "../Stage/CityGeometry.h"
#include <cmath>

using namespace DirectX;
using CityGeometry::Box;
using CityGeometry::Geometry;

namespace
{
    void Brace(Geometry& g, XMFLOAT3 center, float dx, float dy, XMFLOAT4 color)
    {
        const auto first=g.vertices.size();
        const float length=std::hypot(dx,dy);
        Box(g,center,{length*.5f,.09f,.10f},color);
        for(auto i=first;i<g.vertices.size();++i) {
            auto& v=g.vertices[i];
            const float x=v.x-center.x, y=v.y-center.y;
            v.x=center.x+(dx*x-dy*y)/length;
            v.y=center.y+(dy*x+dx*y)/length;
        }
    }
}

bool TitleCity::Build(Mesh& mesh)
{
    Geometry g;
    const XMFLOAT4 asphalt{.30f,.29f,.30f,1}, pavement{.59f,.53f,.47f,1};
    const XMFLOAT4 steel{.20f,.33f,.35f,1}, edge{.36f,.48f,.47f,1};
    Box(g,{0,-.32f,65},{175,.3f,200},asphalt);
    for(float side : {-1.f,1.f})
        Box(g,{side*13,.05f,58},{3,.10f,119},pavement);
    for(int i=-4;i<25;++i)
        Box(g,{0,.015f,i*7.f},{.09f,.012f,1.7f},{.85f,.76f,.58f,1});
    TitleBuildings::AppendGeometry(g);

    Box(g,{3,6.86f,-5},{5.9f,6.86f,5},{.59f,.45f,.37f,1});
    TitleRooftop::AppendGeometry(g);
    Box(g,{0,11.1f,bridgeZ},{16,.53f,1.65f},steel);
    for(float x : {-12.f,12.f}) {
        Box(g,{x,5.4f,bridgeZ},{.65f,5.4f,1.25f},steel);
        Box(g,{x,10.35f,bridgeZ},{1.4f,.27f,1.5f},edge);
    }
    for(float z : {bridgeZ-1.55f,bridgeZ+1.55f}) {
        Box(g,{0,13.55f,z},{16,.13f,.13f},edge);
        for(int i=0;i<=8;++i) {
            Box(g,{-16.f+i*4,12.52f,z},{.10f,1.04f,.12f},steel);
            if(i<8) Brace(g,{-14.f+i*4,12.52f,z},4.f,i%2?1.96f:-1.96f,edge);
        }
    }
    return mesh.Initialize(g.vertices.data(),static_cast<UINT>(g.vertices.size()),sizeof(VertexPositionColor),
        g.indices.data(),static_cast<UINT>(g.indices.size()));
}

