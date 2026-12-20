#pragma once
#include "../../Engine/Graphics/VertexTypes.h"
#include <DirectXMath.h>
#include <cstdint>
#include <vector>

namespace CityGeometry {
struct Geometry {
    std::vector<VertexPositionColor> vertices;
    std::vector<std::uint32_t> indices;
};
inline void Box(Geometry& g,DirectX::XMFLOAT3 p,DirectX::XMFLOAT3 h,DirectX::XMFLOAT4 color,bool includeTop=true) {
    const DirectX::XMFLOAT3 points[]={{-1,-1,-1},{-1,1,-1},{1,1,-1},{1,-1,-1},
        {-1,-1,1},{-1,1,1},{1,1,1},{1,-1,1}};
    const unsigned faces[][4]={{0,1,2,3},{4,7,6,5},{4,5,1,0},{3,2,6,7},{1,5,6,2},{4,0,3,7}};
    const float shades[]={.78f,.88f,.68f,.91f,1.f,.55f};
    for(unsigned f=0;f<6;++f) {
        if(f==4 && !includeTop)continue;
        const auto base=static_cast<std::uint32_t>(g.vertices.size());
        for(auto index:faces[f]){auto v=points[index];g.vertices.push_back({p.x+v.x*h.x,p.y+v.y*h.y,p.z+v.z*h.z,
            color.x*shades[f],color.y*shades[f],color.z*shades[f],color.w});}
        for(auto index:{0u,1u,2u,0u,2u,3u})g.indices.push_back(base+index);
    }
}
}
