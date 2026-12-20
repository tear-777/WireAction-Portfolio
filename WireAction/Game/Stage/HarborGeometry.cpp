#include "HarborGeometry.h"
#include "PortCityLayout.h"
#include <array>
#include <cmath>

using namespace DirectX;
void HarborIsland::AppendStreetPanel(CityGeometry::Geometry& mesh, const PortStreet::Panel& road)
{
    const auto first=static_cast<unsigned>(mesh.vertices.size());
    const float width=road.halfWidth;
    auto vertex = [&](float right,float station,float distance)
    {
        const float height=distance==0 ? .065f : .035f;
        const auto p=road.eastWest ? PortIsland::Point(station,road.axis+right,.065f)
                                   : PortIsland::Point(road.axis-right,station,height);
        const float lane=road.atStart>road.atEnd ? -right : right;
        mesh.vertices.push_back({p.x,p.y,p.z,lane,distance,road.junction ? -width : width,
                                 static_cast<float>(road.style)});
    };
    vertex(-width,road.start,road.atStart);
    vertex( width,road.start,road.atStart);
    vertex( width,road.end,road.atEnd);
    vertex(-width,road.end,road.atEnd);
    for (auto index : {0u,2u,1u,0u,3u,2u}) mesh.indices.push_back(first+index);
}

void HarborIsland::AppendBridgeStep(CityGeometry::Geometry& mesh, const Part& step)
{
    const auto first=mesh.vertices.size();
    AppendGeometry(mesh,step);
    for(size_t i=first;i<mesh.vertices.size();++i)
    {
        auto& v=mesh.vertices[i];
        v.red=v.z-step.center.z;
        v.green=v.x-step.center.x;
        v.blue=step.half.z;
        v.alpha=20; // PortStreets.hlsli, retaining wall and tread
    }
}

void HarborIsland::AppendPortRoad(CityGeometry::Geometry &mesh, const Part &road)
{
    const size_t start = mesh.vertices.size();
    AppendGeometry(mesh, road);
    const auto& d = road.beamDirection;
    const bool beam = road.shape == Shape::Beam;
    const bool alongZ = road.half.z > road.half.x;
    const float length = beam ? std::hypot(d.x,d.z) : 1.f;
    const float x = beam ? d.x/length : (alongZ ? 0.f : 1.f);
    const float z = beam ? d.z/length : (alongZ ? 1.f : 0.f);
    const float width = beam ? road.half.x - std::abs(d.x)*.5f : (alongZ ? road.half.x : road.half.z);
    // PortRoad in SurfacePS interpolates local distances instead of a constant asphalt tint.
    for (size_t i=start; i<mesh.vertices.size(); ++i)
    {
        auto& v = mesh.vertices[i];
        v.red = (v.x-road.center.x)*z - (v.z-road.center.z)*x;
        v.green = v.x*x + v.z*z;
        v.blue = width;
    }
}

void HarborIsland::AppendGeometry(CityGeometry::Geometry &g, const Part &p)
{
    static constexpr XMFLOAT4 palette[] = {{.25f, .50f, .53f, 1}, {.66f, .63f, .54f, 1}, {.31f, .33f, .34f, 1},
                                           {.78f, .71f, .59f, 1}, {.67f, .36f, .23f, 1}, {.47f, .60f, .64f, 1},
                                           {.78f, .71f, .61f, 1}, {.24f, .44f, .41f, 1}, {.28f, .38f, .39f, 1},
                                           {.33f, .38f, .40f, 1}, {.36f, .25f, .17f, 1}, {.38f, .49f, .27f, 1},
                                           {.95f, .79f, .51f, 1}, {.89f, .73f, .42f, 1},
                                           {.34f, .51f, .67f, 1}};
    const auto id = static_cast<unsigned>(p.material);
    auto color = palette[id];
    color.w = static_cast<float>(id);
    if (p.shape == Shape::Box)
    {
        const auto first = g.vertices.size();
        CityGeometry::Box(g, p.center, p.half, color);
        // All slices of one curved tower share its roof line. The launch platform
        // supports also use WestGlass, but keep their standard tint.
        if (p.material == Material::WestGlass &&
            (p.layers & ToCollisionMask(CollisionLayer::CompositeSurface)))
        {
            for (size_t i = first; i < g.vertices.size(); ++i)
                g.vertices[i].green = p.center.y + p.half.y;
        }
        return;
    }
    if (p.shape == Shape::Beam)
    {
        const auto d = XMLoadFloat3(&p.beamDirection), axis = XMVector3Normalize(d);
        const auto right = XMVector3Normalize(
            XMVector3Cross(axis, std::abs(XMVectorGetY(axis)) > .95f ? g_XMIdentityR0 : g_XMIdentityR1));
        const auto up = XMVector3Cross(axis, right);
        const float radius = p.half.x - std::abs(p.beamDirection.x) * .5f;
        const auto first = g.vertices.size();
        CityGeometry::Box(g, {0, 0, 0}, {radius, radius, XMVectorGetX(XMVector3Length(d)) * .5f}, color);
        for (auto i = first; i < g.vertices.size(); i++)
        {
            auto &v = g.vertices[i];
            XMFLOAT3 point;
            XMStoreFloat3(&point, XMLoadFloat3(&p.center) + right * v.x + up * v.y + axis * v.z);
            v.x = point.x;
            v.y = point.y;
            v.z = point.z;
        }
        return;
    }
    constexpr int slices = 9, rings = 5;
    const auto first = static_cast<unsigned>(g.vertices.size());
    for (int j = 0; j <= rings; j++)
        for (int k = 0; k < slices; k++)
        {
            const float y = -XM_PIDIV2 + XM_PI * j / rings, a = XM_2PI * k / slices + .28f * (j % 2);
            const float light = .78f + .20f * std::sin(y) + .08f * std::cos(a);
            g.vertices.push_back({p.center.x + p.half.x * std::cos(y) * std::cos(a),
                                  p.center.y + p.half.y * std::sin(y),
                                  p.center.z + p.half.z * std::cos(y) * std::sin(a), color.x * light,
                                  color.y * light, color.z * light, color.w});
        }
    for (int j = 0; j < rings; j++)
        for (int k = 0; k < slices; k++)
        {
            const unsigned a = first + j * slices + k, b = first + j * slices + (k + 1) % slices;
            for (unsigned i : {a, a + slices, b, b, a + slices, b + slices})
                g.indices.push_back(i);
        }
}
