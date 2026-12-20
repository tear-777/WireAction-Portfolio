#pragma once
#include <DirectXMath.h>
#include "../../Engine/Physics/CollisionTypes.h"
#include <vector>
#include <cmath>
#include <cstdint>

// Logical placement is independent of the placeholder mesh and collision proxy.
// Model import can map AssetKey(kind) to a cached model without changing gameplay.
enum class CityKind { House, Tower, Tree, Bridge, Road };
struct CityPlacement {
    CityKind kind;
    DirectX::XMFLOAT3 center, half;
    DirectX::XMFLOAT4 color;
};
namespace TrainingCity {
constexpr float Extent=600.f;
inline const char* AssetKey(CityKind kind) {
    switch(kind) {
    case CityKind::House:return "city/house";
    case CityKind::Tower:return "city/tower";
    case CityKind::Tree:return "city/tree";
    case CityKind::Bridge:return "city/bridge_segment";
    default:return "city/road";
    }
}
inline bool CollisionProxy(const CityPlacement& item,AxisAlignedBoundingBox& bounds) {
    if(item.kind==CityKind::Road)return false;
    auto p=item.center,h=item.half;
    if(item.kind==CityKind::Tree) {p.y=item.center.y-item.half.y+item.half.y*.56f;h={.65f,item.half.y*.56f,.65f};}
    bounds={{p.x-h.x,p.y-h.y,p.z-h.z},{p.x+h.x,p.y+h.y,p.z+h.z}};return true;
}
inline bool LegacyArea(float x,float z,float margin=0) {
    return x>-80-margin && x<280+margin && z>-105-margin && z<240+margin;
}
inline std::vector<CityPlacement> Build() {
    std::vector<CityPlacement> result;
    std::uint32_t seed=20261106;
    auto random=[&](){seed=1664525u*seed+1013904223u;return float(seed&65535)/65535.f;};
    // Twelve blocks per axis. Wide through-roads and finer gaps within each block.
    for(float x=-495;x<=495;x+=90)for(float z=-495;z<=495;z+=90) {
        if(std::abs(x+315)<70 && std::abs(z-315)<90)continue; // park / bridge district
        for(float dx:{-22.f,22.f})for(float dz:{-22.f,22.f}) {
            const float px=x+dx,pz=z+dz;
            if(LegacyArea(px,pz,16))continue;
            const bool tall=px>90 && pz>260;
            const float height=tall?32+random()*48:8+random()*14;
            const float hx=6+random()*5,hz=6+random()*5;
            const float shade=.82f+random()*.18f;
            result.push_back({tall?CityKind::Tower:CityKind::House,{px,height*.5f,pz},{hx,height*.5f,hz},
                tall?DirectX::XMFLOAT4(.52f*shade,.61f*shade,.64f*shade,1):DirectX::XMFLOAT4(.72f*shade,.65f*shade,.53f*shade,1)});
        }
    }
    // Road pieces are bounded to a block so render culling stays effective.
    for(float road=-540;road<=540;road+=90)for(float along=-540;along<540;along+=90) {
        result.push_back({CityKind::Road,{road,.035f,along+45},{7,.02f,45},{.22f,.24f,.25f,1}});
        result.push_back({CityKind::Road,{along+45,.04f,road},{45,.02f,7},{.22f,.24f,.25f,1}});
    }
    for(float road:{-360.f,0.f,360.f})for(float z=-510;z<=510;z+=30)for(float side:{-1.f,1.f}) {
        const float x=road+side*11.f;
        if(LegacyArea(x,z,6))continue;
        const float height=9+random()*6;
        result.push_back({CityKind::Tree,{x,height*.5f,z},{3.5f,height*.5f,3.5f},{.22f,.41f,.23f,1}});
    }
    // A clear park with three distinct bridge spans/heights; crossing is below the deck.
    for(int i=0;i<3;++i) {
        const float z=245.f+i*70, deck=20.f+i*10;
        result.push_back({CityKind::Bridge,{-315,deck,z},{35,1.5f,5},{.48f,.51f,.54f,1}});
        for(float x:{-347.f,-283.f})result.push_back({CityKind::Bridge,{x,(deck-1.5f)*.5f,z},{3,(deck-1.5f)*.5f,5},{.42f,.45f,.48f,1}});
    }
    return result;
}
}
