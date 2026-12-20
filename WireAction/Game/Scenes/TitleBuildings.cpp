#include "TitleBuildings.h"
#include "../Stage/CityGeometry.h"
#include <cmath>

using namespace DirectX;
using CityGeometry::Box;
using CityGeometry::Geometry;

namespace
{
    // The backdrop is opaque. COLOR.a selects the surface in Buildings.hlsli.
    constexpr float trim = 6.f, office = 7.f, curtainWall = 8.f, foliage = 9.f, wideBayOffice = 10.f;
    constexpr XMFLOAT4 limestone{1.f, .99f, .96f, trim};
    constexpr XMFLOAT4 rail{.18f, .28f, .34f, trim};
    constexpr float storey = 3.2f;

    struct Lot
    {
        float side, streetEdge, front, depth;
        int floors;
        bool terrace;
        float facade = office;
    };

    // Keep the view down the avenue open. Low roofs between taller blocks
    // expose the second row, especially on the approach to the bridge.
    constexpr Lot avenue[] = {
        {-1, 17, -25, 17,  7, false}, {-1, 17,  -5, 18, 6, false},
        {-1, 16,  26, 15,  7, true, wideBayOffice}, {-1, 17,  43, 14, 6, true },
        {-1, 16,  59, 14,  9, true, wideBayOffice}, {-1, 17,  76, 15, 7, true },
        {-1, 16,  94, 13,  9, false}, {-1, 16, 110, 13, 6, true },
        {-1, 17, 126, 14, 10, false}, {-1, 16, 143, 14, 7, false},
        { 1, 17, -20, 16,  6, false}, { 1, 17,  -1, 15, 8, true },
        { 1, 19,  18, 11,  7, true }, { 1, 16,  35, 14, 7, true },
        { 1, 18,  51, 14,  6, true, wideBayOffice}, { 1, 16,  68, 13, 8, true },
        { 1, 17,  84, 13,  7, true, wideBayOffice}, { 1, 16, 100, 14, 9, false},
        { 1, 16, 117, 13,  6, false}, { 1, 17, 133, 15, 8, true }
    };

    // A whole elevation uses one quad. Local coordinates count window bays
    // and floors, so the shader never cuts a window at a corner or roofline.
    void Elevation(Geometry& g, XMFLOAT2 a, XMFLOAT2 b, float bottom, int floors, float material)
    {
        const float top = bottom + storey*floors;
        // Keep a whole number of bays, including on the short penthouse walls.
        const float pitch = material == wideBayOffice ? 4.8f : 3.6f;
        const float bays = std::fmax(1.f, std::round(std::hypot(b.x-a.x,b.y-a.y)/pitch));
        const float rows = static_cast<float>(floors);
        const float seed = std::round(a.x*3.f + a.y*5.f + bottom);
        const auto first = static_cast<std::uint32_t>(g.vertices.size());
        g.vertices.push_back({a.x,bottom,a.y, 0,0,seed,material});
        g.vertices.push_back({a.x,top,   a.y, 0,rows,seed,material});
        g.vertices.push_back({b.x,top,   b.y, bays,rows,seed,material});
        g.vertices.push_back({b.x,bottom,b.y, bays,0,seed,material});
        for (auto index : {0u,1u,2u,0u,2u,3u}) g.indices.push_back(first+index);
    }

    void Block(Geometry& g, float x, float z, float w, float d, float bottom, int floors, float material)
    {
        const XMFLOAT2 a{x-w,z-d}, b{x+w,z-d}, c{x+w,z+d}, e{x-w,z+d};
        Elevation(g,a,b,bottom,floors,material);
        Elevation(g,b,c,bottom,floors,material);
        Elevation(g,c,e,bottom,floors,material);
        Elevation(g,e,a,bottom,floors,material);
        Box(g,{x,bottom+storey*floors,z},{w+.09f,.25f,d+.09f},limestone);
    }

    void Terrace(Geometry& g, const Lot& lot, float y)
    {
        const float x = lot.side * (lot.streetEdge+.33f);
        const float z = lot.front+.35f;
        const float length = lot.depth-.70f;
        // Only the two edges facing the avenue are visible from the title cameras.
        for (float h : {.12f,.85f}) {
            Box(g,{x,y+h,z+length*.5f},{.04f,.04f,length*.5f},rail);
            Box(g,{x+lot.side*6.85f,y+h,z},{6.85f,.04f,.04f},rail);
        }
        for (int i=0; i<=7; ++i) {
            Box(g,{x,y+.43f,z+length*i/7},{.034f,.43f,.034f},rail);
            if (i>0) Box(g,{x+lot.side*1.96f*i,y+.43f,z},{.034f,.43f,.034f},rail);
        }
        for (int i=0; i<5; ++i) {
            const float h = .29f+.045f*((i*2+lot.floors)%3);
            const XMFLOAT4 leaves{.46f,.66f,.20f,foliage};
            Box(g,{x+lot.side*1.1f,y+h,z+length*(.25f+.125f*i)},{.52f,h,length*.0625f},leaves);
            Box(g,{x+lot.side*(3.6f+1.7f*i),y+h,z+1},{.85f,h,.50f},leaves);
        }
    }

    void StreetBlock(Geometry& g, const Lot& lot)
    {
        constexpr float halfWidth = 7.2f;
        const float x = lot.side*(lot.streetEdge+halfWidth);
        const float d = lot.depth*.5f, z = lot.front+d;
        const float height = lot.floors*storey;
        Block(g,x,z,halfWidth,d,0,lot.floors,lot.facade);

        // The rear rows only need the facade and roof silhouette.
        const bool nearStreet = lot.front < 96;
        if (nearStreet) {
            for (int i=1; i<lot.floors; ++i)
                Box(g,{x,storey*i,z},{halfWidth+.105f,.115f,d+.105f},limestone);
        }
        if (!lot.terrace) {
            Box(g,{x,height+1.1f,z+.7f},{3.7f,.88f,3.f},limestone);
        } else if (nearStreet) {
            Terrace(g,lot,height+.25f);
            if (lot.floors == 6)
                Block(g,x+lot.side*1.6f,z+.75f,4.f,3.f,height+.25f,1,office);
            if (lot.floors == 9)
                Block(g,x-lot.side*2.f,z,2.85f,3.f,height+.25f,1,office);
        }
    }

    void Skyline(Geometry& g)
    {
        // Recessed wings and crown distinguish the tower at the vanishing point.
        Block(g,0,166,5.9f,6.f,0,10,curtainWall);
        Block(g,.9f,166,4.3f,4.6f,10*storey+.25f,2,curtainWall);
        Block(g,1.4f,166,2.1f,2.5f,12*storey+.50f,1,curtainWall);
        Box(g,{1.4f,43.7f,166},{.085f,1.6f,.085f},rail);
        Box(g,{5.66f,16.12f,160.2f},{.33f,16.12f,.66f},limestone);
        Box(g,{4.86f,35.6f,161.5f},{.34f,3.36f,.5f},limestone);
        Box(g,{-1.9f,14.5f,159.9f},{.14f,14.5f,.27f},limestone);

        // Slender towers staggered behind the avenue frame the central spire.
        Block(g,-11,220,2.6f,5,0, 9,curtainWall);
        Block(g,-17,245,2.2f,6,0,12,curtainWall);
        Block(g, 12,220,2.8f,5,0,11,curtainWall);
        Block(g, 19,245,2.2f,6,0,10,curtainWall);
        Block(g, 29,254,3.2f,6,0,14,curtainWall);
        for (float side : {-1.f,1.f}) {
            for (int i=0;i<7;++i) {
                const int floors = 7+(i*3+(side>0 ? 1 : 2))%4;
                Block(g,side*42,38.f+20*i,7.5f,8,0,floors,office);
            }
            for (int i=0;i<6;++i) {
                const float x = side*(14+14*i);
                Block(g,x,188.f+7*(i%3),5.8f,6,0,6+(i*2)%5,office);
                const int floors = 9+(i*2+(side>0 ? 1 : 4))%5;
                Block(g,x+side*8,226.f+11*(i%2),3.5f,6,0,floors,curtainWall);
            }
        }
    }
}

void TitleBuildings::AppendGeometry(Geometry& geometry)
{
    for (const auto& lot : avenue) StreetBlock(geometry,lot);
    Skyline(geometry);
}
