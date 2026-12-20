#include "PortCityLayout.h"
#include <cmath>

namespace
{
using namespace CityModel;
using PortIsland::Site;
using PortIsland::SiteKind;
using HarborIsland::Material;
using HarborIsland::Part;
using DirectX::XM_PIDIV2;

struct Building
{
    Id model;
    float width, height, depth; // lot dimensions at authoring scale, excluding trim and roof equipment
};

// Art direction along the high route. Each address names a single existing lot
// (metres east and south), independent of the order in which blocks are built.
struct AvenueLot
{
    float east, south;
    Building building;
};
constexpr Building gridTower{Lattice,46,148,46};
constexpr Building gardenTower{Solarium,46,136,48};
constexpr Building tideHotel{Tide,50,130,46};
constexpr AvenueLot avenue[] {
    {1149,664,gridTower}, {1338,665,gardenTower},
    {1633,761,gridTower}, {1906,761,gardenTower},
    {2364,638,gardenTower}, {2517,637,tideHotel},
    {2719,761,tideHotel}, {2913,665,gridTower},
    {3262,665,gardenTower}
};

Building SelectBuilding(const Site& site, Material wall, float height)
{
    if (site.kind == SiteKind::TwinTower) return {TwinTower,61,180,57};
    if (site.kind == SiteKind::Block || site.kind == SiteKind::Stepped)
    {
        for (const auto& lot : avenue)
        {
            if (std::abs(site.east-lot.east) > 1 || std::abs(site.south-lot.south) > 1) continue;
            // Match both the footprint and the setbacks if a plot gets regenerated.
            if ((site.kind == SiteKind::Stepped) == (lot.building.model == Solarium))
                return lot.building;
        }
    }
    if (site.kind == SiteKind::Gable) return {OldTown,44,42,46};
    if (site.kind == SiteKind::Warehouse) return {Warehouse,100,32,44};
    if (site.kind == SiteKind::Stepped) return {Terrace,45.26971f,118,91.80664f};
    if (site.kind == SiteKind::Canyon) return {Canyon,42,220,51};

    const float x = site.east, y = site.south;
    const bool west = (x > 405 && x < 1310 && y > 581 && y < 862) ||
                      (x > 789 && x < 925 && y > 245 && y < 920);
    if (!west)
    {
        if (height >= 130 && wall == Material::Glass) return {Canyon,42,220,51};
        if (wall == Material::Brick || (height < 61 && x >= 1310)) return {Midrise,46,52,44};
        if (x > 2415 || (wall == Material::Glass && height < 90)) return {Bay,46,90,48};
    }
    if (height >= 90) return {Crown,45.87695f,110,49.41473f};
    if (height >= 61) return {Ribbon,44.93414f,77,41.49707f};
    return {Court,44.84760f,54,48.26587f};
}

void BuildingAt(PortCityLayout& layout, const Site& site, std::span<const Part> parts)
{
    const auto& base = parts[site.begin];
    const auto& last = parts[site.end - 1];
    const float top = last.center.y + last.half.y;
    const auto b = SelectBuilding(site, base.material, top);
    const auto h = base.half;
    // Gables always follow the east-west axis of the original ridgeline.
    const bool turn = b.model != OldTown && b.model != Warehouse && h.z > h.x * 1.5f;
    layout.objects.push_back({b.model, PortIsland::Point(site.east, site.south, 0),
        {2 * (turn ? h.x : h.z) / b.width, top / b.height, 2 * (turn ? h.z : h.x) / b.depth},
        turn ? 0.f : -XM_PIDIV2});

    if (site.end >= parts.size()) return;
    const auto& roof = parts[site.end];
    const auto expected = site.kind == SiteKind::Canyon ? Material::Steel : Material::Slate;
    if (roof.material != expected || roof.shape != HarborIsland::Shape::Box ||
        std::abs(roof.center.y - roof.half.y - top) >= .001f ||
        std::abs(roof.center.x - base.center.x) + roof.half.x > h.x ||
        std::abs(roof.center.z - base.center.z) + roof.half.z > h.z)
        return;

    if (b.model == Bay || b.model == Canyon || b.model == Tide ||
        b.model == Lattice || b.model == Solarium)
    {
        // FC05 is centred at the floor. Preserve the surveyed position and size
        // even on plots where the building itself was rotated.
        layout.objects.push_back({RoofPlant, {roof.center.x,top,roof.center.z},
            {roof.half.x/5, roof.half.y/1.5f, roof.half.z/5}, 0});
        layout.replaced[site.end] = true;
    }
    else if (b.model == Terrace || b.model == Crown || b.model == Court)
        layout.replaced[site.end] = true; // These meshes already contain a plant room.
}

void GlassPanel(PortCityLayout& layout, Part panel)
{
    panel.material = Material::WestGlass;
    layout.pavement.push_back(panel);
}

// Both the root and the lantern are wire anchors. Use their actual world positions
// to keep the tip aligned even on the short arms at the turns in the canal.
void PlaceMast(PortCityLayout& layout, const Site& site, std::span<const Part> parts)
{
    const auto& base = parts[site.begin];
    const auto& tip = parts[site.end - 1];
    const bool cross = site.kind == SiteKind::TurnMast;
    const bool large = site.kind == SiteKind::RiverMast;
    const float span = cross ? tip.center.z - base.center.z : tip.center.x - base.center.x;
    const float yaw = cross ? (span > 0 ? DirectX::XM_PI : 0.f) : (span > 0 ? -XM_PIDIV2 : XM_PIDIV2);
    const float shoulder = tip.center.y - tip.half.y + (large ? 2.5f : cross ? 2.f : .1f);
    const float radius = large ? 4.5f : 3.f;
    const float bottom = base.center.y - base.half.y;
    layout.objects.push_back({large ? RiverPier : CanalPier, PortIsland::Point(site.east,site.south,bottom),
        {base.half.x/radius, (shoulder-bottom)/32, base.half.z/radius}, yaw});
    if (std::abs(span) > .01f)
        layout.objects.push_back({BracedArm, {base.center.x, shoulder, base.center.z},
            {large ? 1.5f : 1.f, large ? 1.65f : 1.f, std::abs(span)/16}, yaw});
    layout.objects.push_back({LightHead, {tip.center.x,tip.center.y-tip.half.y,tip.center.z},
        {tip.half.z/2, tip.half.y/1.55f, tip.half.x/2}, -XM_PIDIV2});
}

void PlaceSite(PortCityLayout& layout, const Site& site, std::span<const Part> parts)
{
    const auto place = [&](unsigned model) {
        layout.objects.push_back({model, PortIsland::Point(site.east,site.south,0), {1,1,1}, -XM_PIDIV2});
    };
    switch (site.kind)
    {
    case SiteKind::Bridge:
        if (site.variation > Bridge6 - Bridge1) return;
        place(Bridge1 + site.variation);
        break;
    case SiteKind::CentralTower: place(CentralTower); break;
    case SiteKind::SkyGallery:
    {
        const auto& deck = parts[site.begin];
        layout.objects.push_back({SkyGallery,
            {deck.center.x,deck.center.y-deck.half.y,deck.center.z},
            {deck.half.z/46.5f,deck.half.y/5.5f,deck.half.x/7.5f}, -XM_PIDIV2});
        break;
    }
    case SiteKind::Clock: place(Clock); break;
    case SiteKind::Beacon:
    case SiteKind::Observatory:
    {
        const auto model = site.kind == SiteKind::Beacon
            ? Building{Beacon,23,49,23} : Building{Observatory,34,92,33};
        const auto& base = parts[site.begin];
        const auto& tip = parts[site.end - 1];
        layout.objects.push_back({model.model, PortIsland::Point(site.east,site.south,0),
            {2 * base.half.z / model.width, (tip.center.y + tip.half.y) / model.height,
             2 * base.half.x / model.depth}, -XM_PIDIV2});
        break;
    }
    case SiteKind::ParkElm:
    {
        // Scale from the trunk so the leaves can extend beyond the wire target.
        const auto& trunk = parts[site.begin];
        const auto& c = trunk.center;
        const float width = 2 * trunk.half.x / .74f;
        layout.objects.push_back({Elm, {c.x, c.y - trunk.half.y, c.z},
            {width,2 * trunk.half.y / 5.5f,width}, std::fmod(c.x + c.z, DirectX::XM_2PI)});
        break;
    }
    case SiteKind::Wheel: place(Wheel); break;
    case SiteKind::Stadium: place(Stadium); break;
    case SiteKind::Crane: place(Crane); break;
    case SiteKind::CanalLight:
    case SiteKind::RiverMast:
    case SiteKind::TurnMast:
        PlaceMast(layout, site, parts);
        break;
    case SiteKind::RiverStation:
        layout.objects.push_back({RiverLookout, PortIsland::Point(site.east,site.south,0),
            {1,parts[site.begin].half.y/16,1}, -XM_PIDIV2});
        break;
    case SiteKind::Viaduct:
    {
        const float halfLength = parts[site.begin].half.z;
        for (float dx = 30 - halfLength; dx < halfLength; dx += 60)
            layout.objects.push_back({RailDeck, PortIsland::Point(site.east+dx,site.south,0), {1,1,1}, -XM_PIDIV2});
        break;
    }
    case SiteKind::ViaductPier: place(RailPier); break;
    case SiteKind::Curved:
        // Preserve the playable rounded and wedge outlines at the bend.
        for (size_t i = site.begin; i < site.end; ++i) GlassPanel(layout, parts[i]);
        break;
    case SiteKind::Block:
    case SiteKind::Stepped:
    case SiteKind::TwinTower:
    case SiteKind::Gable:
    case SiteKind::Warehouse:
    case SiteKind::Canyon:
        BuildingAt(layout, site, parts);
        break;
    }
    for (size_t i = site.begin; i < site.end; ++i)
    {
        const auto& p = parts[i];
        if (site.kind == SiteKind::Bridge && (p.layers & ToCollisionMask(CollisionLayer::StairTread))) continue;
        if (site.kind == SiteKind::Crane && p.material == Material::Paint && p.center.y < 1) continue;
        layout.replaced[i] = true;
    }
}
}

PortCityLayout PortCityLayout::Build(const PortIsland::Plan& plan)
{
    PortCityLayout layout;
    const auto& parts = plan.parts;
    layout.replaced.resize(parts.size());
    layout.objects.reserve(plan.sites.size() + 512);
    layout.AppendWestStreets(plan);
    for (const auto& site : plan.sites) PlaceSite(layout, site, parts);
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& part = parts[i];
        if (layout.replaced[i]) continue;
        if (part.material == Material::Bark && i + 1 < parts.size() &&
            parts[i+1].material == Material::Leaf && parts[i+1].shape == HarborIsland::Shape::Crown)
        {
            const auto& crown = parts[i+1];
            const float scale = (crown.center.y + crown.half.y) / 9.67f;
            const auto& c = part.center;
            layout.objects.push_back({Elm, {c.x, c.y - part.half.y, c.z},
                {scale,scale,scale}, std::fmod(c.x + c.z, DirectX::XM_2PI)});
            layout.replaced[i] = layout.replaced[i+1] = true;
        }
        else if (part.material == Material::Glass && part.center.y == part.half.y &&
                 part.layers == PortIsland::Solid && part.half.x < 15)
        {
            // Slender supports of the western launch platform.
            GlassPanel(layout, part);
            layout.replaced[i] = true;
        }
    }
    layout.AppendPublicSpaces(plan);
    layout.AppendDistrictStreets(plan);
    layout.AppendWaterfront();
    return layout;
}
