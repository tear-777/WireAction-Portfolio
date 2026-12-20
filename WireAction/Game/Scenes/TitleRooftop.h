#pragma once
#include <DirectXMath.h>

namespace CityGeometry { struct Geometry; }

namespace TitleRooftop
{
    // Shared by the mesh builder and the condenser's projected shadow in CityPS.
    struct Housing
    {
        DirectX::XMFLOAT4 center;
        DirectX::XMFLOAT4 halfSize;
    };
    inline constexpr Housing condenser{{5.71f,14.35f,-.40f,0}, {.29f,.245f,.225f,0}};

    void AppendGeometry(CityGeometry::Geometry& geometry);
}
