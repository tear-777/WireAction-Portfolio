#include "PortIsland.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace PortIsland
{
namespace
{
using Parts = std::vector<HarborIsland::Part>;
using Material = HarborIsland::Material;
using Shape = HarborIsland::Shape;
constexpr CollisionMask ground = ToCollisionMask(CollisionLayer::World);
using Path = std::vector<PlanPoint>;

// The map uses three Chaikin passes. Only the river retains its end points.
Path Smooth(Path path, bool closed)
{
    for (int pass = 0; pass < 3; ++pass)
    {
        Path next;
        next.reserve(path.size() * 2);
        if (!closed) next.push_back(path.front());
        const auto segments = closed ? path.size() : path.size() - 1;
        for (size_t i = 0; i < segments; ++i)
        {
            const auto a = path[i], b = path[(i + 1) % path.size()];
            next.push_back({.75f * a.east + .25f * b.east, .75f * a.south + .25f * b.south});
            next.push_back({.25f * a.east + .75f * b.east, .25f * a.south + .75f * b.south});
        }
        if (!closed) next.push_back(path.back());
        path.swap(next);
    }
    return path;
}

Path Coastline()
{
    auto coast = Smooth({
        {0,1260}, {65,850}, {228,605}, {562,520}, {821,221}, {1020,136}, {1390,142}, {1680,234},
        {2080,114}, {2490,-15}, {2860,30}, {3080,99}, {3270,310}, {3710,398}, {3920,544}, {4020,815},
        {3890,1120}, {3610,1210}, {3200,1100}, {3000,1070}, {2710,1210}, {2510,1390}, {2520,1590},
        {2720,1810}, {3060,1760}, {3370,1870}, {3740,1900}, {3900,2020}, {3770,2320}, {3410,2480},
        {3010,2460}, {2760,2580}, {2410,2810}, {2040,2770}, {1630,2680}, {1440,2450}, {1210,2560},
        {800,2560}, {618,2390}, {551,2180}, {224,2110}, {118,1870}, {183,1610}}, true);
    const auto [west, east] = std::minmax_element(coast.begin(), coast.end(),
        [](PlanPoint a, PlanPoint b) { return a.east < b.east; });
    const auto [north, south] = std::minmax_element(coast.begin(), coast.end(),
        [](PlanPoint a, PlanPoint b) { return a.south < b.south; });
    const float x0 = west->east, y0 = north->south;
    const float sx = 4000 / (east->east - x0), sy = 2800 / (south->south - y0);
    for (auto& p : coast) p = {(p.east - x0) * sx, (p.south - y0) * sy};
    return coast;
}

float SouthAt(PlanPoint a, PlanPoint b, float east)
{
    return a.south + (b.south - a.south) * (east - a.east) / (b.east - a.east);
}

struct Span
{
    float north, south;
};
using Section = std::vector<Span>;

// A north-south line can leave the coast and re-enter it across the eastern bay.
Section LandSection(float east)
{
    const auto coast = Shoreline();
    std::vector<float> crossings;
    auto a = coast.back();
    for (auto b : coast)
    {
        if ((a.east > east) != (b.east > east)) crossings.push_back(SouthAt(a, b, east));
        a = b;
    }
    std::sort(crossings.begin(), crossings.end());
    Section result;
    const float river = River(east), radius = .5f * ChannelWidth(east);
    for (size_t i = 1; i < crossings.size(); i += 2)
    {
        const float start = crossings[i - 1], end = crossings[i];
        if (east >= 2860)
            result.push_back({start, end});
        else
        {
            if (start < river - radius) result.push_back({start, (std::min)(end, river - radius)});
            if (end > river + radius) result.push_back({(std::max)(start, river + radius), end});
        }
    }
    return result;
}

bool Contains(const Section& section, float north, float south)
{
    for (auto span : section)
        if (north >= span.north && south <= span.south) return true;
    return false;
}

constexpr int strip = 8;
using Island = std::array<Section, 4000 / strip>;

void AppendGround(Parts& parts, Island& island)
{
    constexpr float water = HarborIsland::WaterSurfaceY;
    Box(parts, Material::Sea, 2000, 1400, water - .24f, 10000, 10000, .24f);
    for (int i = 0; i < static_cast<int>(island.size()); ++i)
    {
        const float x = (i + .5f) * strip;
        island[i] = LandSection(x);
        const float center = River(x), radius = .5f * ChannelWidth(x);
        for (auto [a, b] : island[i])
        {
            // Stone keeps the paving free of the legacy island's automatic street grid.
            Box(parts, Material::Stone, x, (a + b) * .5f, -5, strip, b - a, 5, ground);
            if (b - a < 4) continue;
            if (b == center - radius || a == center + radius)
            {
                const float lip = b == center - radius ? b - .85f : a + .85f;
                Box(parts, Material::Steel, x, lip, -4, strip, 1.8f, 4.14f);
            }
        }
    }
}

// Clip the full road width against the same strips used for collision. Each
// uninterrupted run becomes one surface even on the longest east-west avenue.
void Street(Parts& parts, const Island& island, float axis, float width, bool eastWest)
{
    const float half = width * .5f;
    const int length = eastWest ? 4000 : 2800;
    if (axis < half || axis + half > (eastWest ? 2800 : 4000)) return;
    auto onIsland = [&](int at) {
        if (eastWest) return Contains(island[at / strip], axis - half, axis + half);
        for (int i = int((axis - half) / strip); i <= int((axis + half) / strip); ++i)
            if (!Contains(island[i], float(at), float(at + strip))) return false;
        return true;
    };
    for (int at = 0; at < length;)
    {
        if (!onIsland(at)) { at += strip; continue; }
        const int start = at;
        do { at += strip; } while (at < length && onIsland(at));
        const float size = float(at - start), mid = (at + start) * .5f;
        const float x = eastWest ? mid : axis, y = eastWest ? axis : mid;
        const float top = eastWest ? .065f : .035f;
        Box(parts, Material::Road, x, y, 0, eastWest ? size : width, eastWest ? width : size, top);
        if (width >= 35)
            Box(parts, Material::Paint, x, y, top, eastWest ? size : .65f, eastWest ? .65f : size, .016f);
    }
}

void AppendStreets(Parts& parts, const Island& island)
{
    for (float x : StreetsX) Street(parts, island, x, RoadWidthX(x), false);
    for (float y : StreetsY) Street(parts, island, y, RoadWidthY(y), true);
    // Bury the square beam so that just the road surface shows above the paving.
    auto avenue = [&](PlanPoint a, PlanPoint b, float width) {
        const float r = .5f * width;
        Beam(parts, Material::Road, Point(a.east, a.south, .09f - r), Point(b.east, b.south, .09f - r), r);
        Beam(parts, Material::Paint, Point(a.east, a.south, -.3f), Point(b.east, b.south, -.3f), .41f);
    };
    avenue({543,1126}, {2415,195}, 41);
    avenue({927,2405}, {2250,1620}, 41);
    avenue({1240,1345}, {1240,1742}, 20);
    avenue({1759,831}, {1759,1060}, 21);
    avenue({1759,1060}, {1752,1141}, 21);
    avenue({1752,1141}, {1732,1209}, 21);
    avenue({1732,1209}, {1701,1254}, 21);
}

void AppendParkAndPlaza(Parts& parts)
{
    // Thin, non-colliding courses over the continuous ground collider.
    auto oval = [&](Material mat, float x, float y, float rx, float ry, float top) {
        constexpr int rows = 24;
        const float depth = 2 * ry / rows;
        for (int i = 0; i < rows; ++i)
        {
            const float t = (2 * i + 1.f) / rows - 1;
            Box(parts, mat, x, y + t * ry, 0, 2 * rx * std::sqrt(1 - t * t), depth, top);
        }
    };
    Box(parts, Material::Stone, 2181, 965.5f, 0, 394, 447, .10f);
    Box(parts, Material::Leaf, 2181, 965.5f, 0, 382, 435, .12f);
    Box(parts, Material::Stone, 2184, 965.5f, 0, 14, 435, .15f);
    Box(parts, Material::Slate, 2181, 1001, 0, 382, 21, .16f);
    oval(Material::Stone, 2110, 1042, 63, 94, .18f);
    oval(Material::Sea, 2110, 1042, 53, 84, .20f);
    oval(Material::Stone, 2202, 912, 45, 45, .17f);

    Box(parts, Material::Stone, 1434.5f, 1494.5f, 0, 217, 181, .12f);
    oval(Material::Slate, 1435, 1490, 68, 68, .14f);
    oval(Material::Stone, 1435, 1490, 52, 52, .16f);
    for (int i = 0; i < 9; ++i)
    {
        const float a = DirectX::XM_2PI * i / 9;
        const float x = 1435 + 39 * std::sin(a), y = 1490 + 39 * std::cos(a);
        Box(parts, Material::Copper, x, y, .16f, 3, 3, .15f, 0, true);
        Box(parts, Material::Light, x, y, .31f, 2, 2, .1f, 0, true);
    }
}

void CanalLight(Plan& plan, float x, float y, float arm, float h)
{
    auto& parts = plan.parts;
    const auto start = parts.size();
    Box(parts, Material::Stone, x, y, 0, 6, 6, 8, Solid);
    Box(parts, Material::Steel, x, y, 8, 3, 3, h - 8, Solid);
    if (std::abs(arm) > 3)
    {
        // The thin brackets are decorative. Only the post and lantern take a wire.
        Box(parts, Material::Steel, x, y + arm * .5f, h - 2, 3, std::abs(arm), 2);
        Beam(parts, Material::Copper, Point(x, y, h - 12), Point(x, y + arm, h - 1), .65f);
    }
    else arm = 0;
    Box(parts, Material::Light, x, y + arm, h - 2.1f, 4, 4, 3.1f, Solid);
    plan.Record(SiteKind::CanalLight, start, x, y);
}

void AppendCanalLights(Plan& plan)
{
    // Follow the inside bank of each bend. Keep the line between bridge openings clear.
    constexpr float spacing = 54.f;
    // The last crossing is over the open bay, beyond the canal.
    for (size_t span = 1; span + 1 < std::size(MajorX); ++span)
    {
        const float a = MajorX[span - 1], b = MajorX[span];
        const float start = River(a), end = River(b);
        const float side = start + end < 2 * River((a + b) * .5f) ? -1.f : 1.f;
        const int intervals = static_cast<int>(std::ceil((b - a) / (b == MajorX[3] ? 58.f : spacing)));
        for (int i = 1; i < intervals; ++i)
        {
            const float t = static_cast<float>(i) / intervals;
            const float x = a + (b - a) * t;
            const float y = River(x) + side * (.5f * ChannelWidth(x) + 7);
            const float clearance = std::abs(y - (start + (end - start) * t));
            const float arm = std::clamp(clearance - 14.f, 0.f, 16.f);
            // Step down towards the lowest crossing to leave room to dive under the road.
            const bool lowApproach = b == MajorX[3] && b - x < 170.f;
            CanalLight(plan, x, y, -side * arm, lowApproach ? 24.f : (i % 3 == 0 ? 42.f : 34.f));
        }
    }
    // Last land before the bay. Give the player a way back up over the south quay.
    for (float x : {2462.f, 2504.f})
        CanalLight(plan, x, River(x) + .5f * ChannelWidth(x) + 7, -16, 48);
}

void AppendRiverfront(Plan& plan)
{
    auto& parts = plan.parts;
    // A setback on the outer bend leaves a straight exit from the bridge open at roof height.
    struct Anchor { float east, height; };
    constexpr Anchor banks[]{{1788,80}, {1648,66}, {1568,52}, {1495,42},
                             {1360,48}, {1280,69}, {1200,92}, {1110,114}};
    for (auto [x, h] : banks)
    {
        const auto start = parts.size();
        const bool tower = x <= 1280;
        const float setback = x <= 1200 ? 94.f : tower ? 72.f : 58.f;
        const float y = x == 1788 ? 1228 : River(x) - setback;
        if (tower)
        {
            const float base = h * .32f;
            Box(parts, Material::Stone, x, y, 0, 34, 31, base, Solid);
            Box(parts, Material::Glass, x, y, base, 22, 21, h - 10 - base, Solid);
            Box(parts, Material::Copper, x, y, h - 10, 34, 31, 2, Solid);
            Box(parts, Material::Glass, x, y, h - 8, 33, 30, 7, Solid);
            Box(parts, Material::Stone, x, y, h - 1, 34, 31, 1, Solid);
            Box(parts, Material::Steel, x, y + 19, h - 8, 4, 8, 4, Solid);
            Box(parts, Material::Light, x, y + 23, h - 7, 3, 1, 2);
        }
        else
        {
            const float base = h * .33f;
            Box(parts, Material::Stone, x, y, 0, 9, 9, base, Solid);
            Box(parts, Material::Steel, x, y, base, 4.5f, 4.5f, h - base - 2, Solid);
            Box(parts, Material::Steel, x, y + 5, h - 2, 4.5f, 15, 4, Solid);
            Beam(parts, Material::Copper, Point(x, y, h * .72f), Point(x, y + 12, h), 1.25f);
            Box(parts, Material::Light, x, y + 12, h - 2.5f, 6, 5, 5, Solid);
        }
        plan.Record(tower ? SiteKind::RiverStation : SiteKind::RiverMast, start, x, y);
    }
    for (float x = 220; x < 2520; x += 29)
    {
        bool atBridge = false;
        for (float bridge : MajorX)
            if (std::abs(x - bridge) <= 36) atBridge = true;
        if (atBridge) continue;
        for (float side : {-1.f, 1.f})
        {
            const float y = River(x) + side * (.5f * ChannelWidth(x) + 47);
            if (!IsLand(x, y) || (side < 0 && x > 1695 && x < 1822)) continue;
            const float h = 7 + 2 * std::sin(x * .41f + side);
            Box(parts, Material::Bark, x, y, 0, .85f, .85f, .62f * h);
            parts.push_back({Point(x, y, .7f * h), {2.6f, .32f * h, 2.6f}, Material::Leaf, 0, Shape::Crown});
        }
    }
}


void AppendViaduct(Plan& plan)
{
    auto& parts = plan.parts;
    const auto start = parts.size();
    constexpr float y = 1742;
    Box(parts, Material::Steel, 1435, y, 20, 2040, 17, 5, Solid);
    for (float side : {-1.f, 1.f})
    {
        Box(parts, Material::Slate, 1435, y + side * 5, 25, 2040, 2.5f, .24f);
        Box(parts, Material::Stone, 1435, y + side * 8, 24, 2040, 1.2f, 1.6f);
    }
    plan.Record(SiteKind::Viaduct, start, 1435, y);
    for (float x = 445; x < 2430; x += 60)
    {
        bool junction = false;
        for (float street : MajorX)
            if (std::abs(street - x) <= 25) junction = true;
        if (junction) continue;
        Box(parts, Material::Stone, x, y, 0, 6, 12, 20, Solid);
        Box(parts, Material::Slate, x, y, 17, 8, 16, 3);
        plan.Record(SiteKind::ViaductPier, parts.size() - 2, x, y);
    }

    // Light masts along the outside of the west turn, then on both sides of the bridge approach.
    // Leave the inside corner clear for a wide turn towards the coast.
    constexpr float bridge = MajorX[0];
    auto mast = [&](float x, float south, float h, float side) {
        const auto first = parts.size();
        Box(parts, Material::Stone, x, south, 0, 5, 3.75f, 12, Solid);
        Box(parts, Material::Steel, x, south, 12, 4, 3.5f, h - 14, Solid);
        Box(parts, Material::Copper, x + side * 3, south, h - 2, 10, 4, 4, Solid);
        Beam(parts, Material::Steel, Point(x, south, h - 12), Point(x + side * 8, south, h), 1);
        Box(parts, Material::Light, x + side * 10, south, h - 2, 4, 5, 4, Solid);
        plan.Record(SiteKind::TurnMast, first, x, south);
    };
    mast(437, y + 20, 64, -1);
    for (float side : {-1.f, 1.f})
    {
        mast(595, y + side * 20, 60, -1);
        mast(bridge - 21, y + side * 20, 68, 1);
        mast(bridge + side * 21, 1672, 68, -side);
        mast(bridge + side * 21, 1605, 60, -side);
        mast(bridge + side * 21, 1570, 62, -side);
        mast(bridge + side * 21, 1410, 62, -side);
    }
}

void AppendQuays(Plan& plan)
{
    auto& parts = plan.parts;
    struct Quay { float east, south, depth; };
    constexpr Quay quays[]{{302,2025,99}, {409,2085,89}, {512,2110,90}};
    for (auto [x, front, depth] : quays)
    {
        const float y = front + 8;
        Box(parts, Material::Slate, x, front + (depth - 64) * .5f, -5, 54, depth + 64, 5.12f, ground);
        const auto start = parts.size();
        for (float side : {-1.f, 1.f})
        {
            Box(parts, Material::Paint, x + 22 * side, front + (depth - 64) * .5f, .12f, 1, depth + 62, .04f);
            Beam(parts, Material::Copper, Point(x + side * 15, y, 0), Point(x, y, 63), 2.7f);
        }
        Box(parts, Material::Steel, x, y, 0, 5, 7, 63, Solid);
        Box(parts, Material::Copper, x, y + 26, 43.5f, 7, 106, 7, Solid);
        Box(parts, Material::Paint, x, y - 20, 37, 12, 12, 6.5f, Solid);
        Beam(parts, Material::Steel, Point(x, y + 68, 47), Point(x, y, 63), 1);
        Box(parts, Material::Steel, x, y + 65, 24, 2, 2, 19.5f, Solid);
        Box(parts, Material::Paint, x, y + 65, 23, 5, 5, 3, Solid);
        plan.Record(SiteKind::Crane, start, x, y);
    }
}
} // namespace

std::span<const PlanPoint> Shoreline()
{
    static const Path coast = Coastline();
    return coast;
}

float River(float east)
{
    static const Path path = Smooth({{-220,1390}, {410,1510}, {810,1460}, {1230,1240}, {1620,1280},
                                     {2060,1450}, {2310,1480}, {2650,1360}, {2860,1370}}, false);
    for (size_t i = 1; i < path.size(); ++i)
        if (east <= path[i].east) return SouthAt(path[i - 1], path[i], east);
    return path.back().south;
}

float ChannelWidth(float east)
{
    return 100 + (std::max)(0.f, 590 - east) * .06f + (std::max)(0.f, east - 2290) * .17f;
}

bool IsLand(float east, float south)
{
    return Contains(LandSection(east), south, south);
}

void AppendTerrain(Plan& plan)
{
    auto& parts = plan.parts;
    Island island;
    AppendGround(parts, island);
    AppendStreets(parts, island);
    AppendParkAndPlaza(parts);
    AppendCanalLights(plan);
    AppendRiverfront(plan);
    AppendViaduct(plan);
    AppendQuays(plan);
}
} // namespace PortIsland
