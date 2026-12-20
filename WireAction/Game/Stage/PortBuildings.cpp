#include "PortIsland.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace PortIsland
{
namespace
{
using HarborIsland::Material;
using HarborIsland::Part;
using HarborIsland::Shape;
using Parts = std::vector<Part>;
constexpr CollisionMask upper = Solid | ToCollisionMask(CollisionLayer::CompositeSurface);

struct Plot
{
    float x, y, w, d; // Centre, east-west width and north-south depth on the plan.
};
constexpr Plot park{2181, 965.5f, 382, 435}, stadium{753, 2271, 276, 187}, wheel{3490, 2023, 128, 47};
constexpr Plot tower{1759, 788, 80, 78}, west{725, 785, 61, 57}, twinA{3020, 638, 61, 57},
               twinB{3149, 638, 61, 57}, south{2485, 2070, 63, 62}, clockTower{1503, 1806, 35, 33},
               lookout{2202, 912, 34, 33}, lighthouse{3635, 1092, 23, 23};
constexpr Plot landmarks[]{tower, west, twinA, twinB, south, clockTower, lookout, lighthouse};

// Keep the lake, both promenades and the view of the main observatory open.
struct TowerSite { Plot lot; float height; };
constexpr TowerSite parkTowers[]{
    {{2118,794,18,17},76}, {{2319,835,18,17},71},
    {{2147,948,17,16},69}, {{2055,1109,16,16},72}
};
struct TallElm { float east, south, height; };
constexpr TallElm parkTrees[]{
    // Northern meadow and the approaches from the boulevard.
    {2070,766,59}, {2030,839,52}, {2160,838,47}, {2227,805,56}, {2273,765,49},
    {2010,900,46}, {2072,888,60}, {2121,841,52}, {2276,890,54}, {2353,891,50},
    // North bank of the lake and the two ends of the cycle path.
    {2008,975,51}, {2070,957,56}, {2110,929,59}, {2223,969,53},
    {2278,977,58}, {2346,964,46}, {2038,1028,60}, {2222,1033,51}, {2335,1027,53},
    // Southern lawn.
    {2035,1077,48}, {2121,1161,61}, {2162,1110,51}, {2225,1103,54},
    {2276,1078,56}, {2277,1162,49}, {2344,1104,53}
};

// The inside-bend lights are on the opposite bank here. Keep the lanterns
// behind the promenade, staggered between the street mouths and bridge stairs.
constexpr TowerSite canalBeacons[]{
    {{292,1576,17,17},61}, {{510,1576,16,16},62}, {{737,1577,18,18},68},
    {{2177,1581,18,18},68}, {{2322,1575,16,16},61}
};
constexpr TallElm canalElms[]{
    // West mouth and the warehouse approach.
    {171,1574,55}, {213,1580,57}, {339,1578,58}, {465,1580,54}, {574,1581,58},
    {632,1571,55}, {698,1578,61}, {772,1570,51}, {881,1489,61},
    // Outside of the bend between the two bridges, on the north bank.
    {995,1284,61}, {1037,1273,61},
    // East quay.
    {1911,1486,62}, {2119,1576,55}, {2229,1585,61}, {2273,1584,60}, {2380,1579,58},
    // Shoreline trees at the north bend and the south bridge approach.
    {2595,1219,56}, {2716,1161,54}, {3127,1843,55}
};

bool NearParkPlanting(float x, float y)
{
    for (const auto& [lot, height] : parkTowers)
        if (std::abs(x - lot.x) < lot.w * .5f + 5 && std::abs(y - lot.y) < lot.d * .5f + 5)
            return true;
    for (const auto& tree : parkTrees)
        if (std::hypot(x - tree.east, y - tree.south) < 7)
            return true;
    return false;
}

bool InPark(float x, float y, float extra = 0)
{
    return std::abs(x - park.x) < park.w * .5f + extra && std::abs(y - park.y) < park.d * .5f + extra;
}

bool CanBuild(Plot p)
{
    const auto [x, y, w, d] = p;
    const float rx = w * .5f, ry = d * .5f;
    for (const auto& a : {stadium, wheel})
        if (std::abs(x - a.x) < rx + a.w * .5f + 17 && std::abs(y - a.y) < ry + a.d * .5f + 15)
            return false;
    // Reserve the dive, its turn toward the canal, the cross street, wedge, square and docks.
    if ((x + rx > 1696 && x - rx < 1822 && y + ry > 860 && y - ry < 1130) ||
        (x + rx > 1680 && x - rx < 1805 && y + ry > 1117 && y - ry < 1230) ||
        (std::abs(x - 1240) < rx + 14 && y + ry > 1350 && y - ry < 1742) ||
        (x + rx > 1574 && x - rx < 1689 && y + ry > 457 && y - ry < 575) ||
        (x > 1270 && x < 1572 && y > 1375 && y < 1608) || (x < 644 && y > 1940) ||
        InPark(x, y, std::max(rx, ry)))
        return false;
    for (const auto& a : landmarks)
        if (std::abs(x - a.x) < rx + a.w * .5f + 12 && std::abs(y - a.y) < ry + a.d * .5f + 12)
            return false;
    const auto nearRoad = [&](float x0, float y0, float x1, float y1) {
        const float dx = x1 - x0, dy = y1 - y0;
        const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
        return std::hypot(x - x0 - t * dx, y - y0 - t * dy) < 28 + rx * .48f + ry * .9f;
    };
    if (nearRoad(543, 1126, 2415, 195) || nearRoad(927, 2405, 2250, 1620))
        return false;
    for (float a : {x - rx - 21, x + rx + 21})
        for (float b : {y - ry - 21, y + ry + 21})
            if (!IsLand(a, b) || (a < 2640 && std::abs(b - River(a)) < ChannelWidth(a) * .5f + 45))
                return false;
    return true;
}

void Stepped(Parts& parts, Plot p, float height, bool twin = false)
{
    const auto [x, y, w, d] = p;
    Box(parts, Material::Plaster, x, y, 0, w, d, height * .185f, Solid);
    Box(parts, Material::Glass, x, y, height * .185f, w * .84f, d * .83f, height * .615f, upper);
    Box(parts, twin ? Material::Glass : Material::Plaster, x, y, height * .8f, w * (twin ? .82f : .68f),
        d * .69f, height * .2f, upper);
}

// Chords keep the rounded and triangular footprints playable with the same boxes used for rendering.
void Sliced(Parts& parts, Plot p, float height, bool wedge)
{
    const int slices = wedge ? 10 : 5;
    const float depth = p.d / slices;
    for (int i = 0; i < slices; ++i)
    {
        const float t = (i + .5f) / slices;
        const float width = p.w * (wedge ? 1 - t : 2 * std::sqrt(t * (1 - t)));
        Box(parts, Material::Glass, p.x - (wedge ? (p.w - width) * .5f : 0), p.y + p.d * (t - .5f),
            0, width, depth, height, upper);
    }
}

struct Districts
{
    Plan& plan;
    Parts& parts;
    std::vector<Plot> gardens{park};

    // Match the plan's unsigned 32-bit sequence. A change to draw order shifts all subsequent blocks.
    std::uint32_t seed = 1225124;
    float Draw(float lo = 0, float hi = 1)
    {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * (seed / 4294967296.f);
    }

    float Height(float x, float y, bool old, bool port, int subdivision)
    {
        float h = old ? Draw(25, 55) : port ? Draw(22, 49) : Draw(33, 70);
        struct Peak { float x, y, radiusX, radiusY, height; };
        constexpr Peak peaks[]{{1740, 727, 476, 420, 220}, {730, 806, 349, 298, 136},
                               {3070, 674, 475, 328, 176}, {2460, 2130, 391, 298, 145}};
        for (auto peak : peaks)
        {
            const float dx = (peak.x - x) / peak.radiusX, dy = (peak.y - y) / peak.radiusY;
            const float f = dx * dx + dy * dy;
            if (f < 1.52f && !old && !port)
                h = std::max(h, (peak.height - 18) * std::exp(-.93f * f) * Draw(.6f, 1.1f) + 19);
        }
        if (x < 2600 && std::abs(y - River(x)) < 167)
            h *= .83f;
        if (subdivision)
            h *= .86f;
        // Keep wire anchors high along both sides of the 46 m boulevard.
        if (x > 563 && x < 3355 && y > 420 && y < 928)
        {
            const float r = std::abs(y - 710);
            const float f = std::clamp((291 - r) / 170, 0.f, 1.f);
            h = std::max(h, 51 + f * (46 + 17 * std::sin(x / 140) + Draw(-7, 20)));
            if (r < 121)
                h = std::max(h, Draw(95, 122));
        }
        if (y > 1001 && y < 1220 && x > 1510 && x < 1910)
            h = std::min(h, 135 - (y - 1001) * .37f);
        if (y > 1370 && y < 1630 && x > 1150 && x < 1560)
            h = std::min(h, 47.f);
        return std::clamp(h, 20.f, 220.f);
    }

    void FillLot(float left, float right, float back, float front, bool old, bool port, int level = 0)
    {
        const Plot lot{(left + right) * .5f, (back + front) * .5f, right - left, front - back};
        const auto [x, y, w, d] = lot;
        if (w < 16 || d < 16)
            return;
        if (!CanBuild(lot))
        {
            if (level >= 2 || std::max(w, d) <= 48)
                return;
            if (w >= d)
            {
                FillLot(left, x - 4, back, front, old, port, level + 1);
                FillLot(x + 4, right, back, front, old, port, level + 1);
            }
            else
            {
                FillLot(left, right, back, y - 4, old, port, level + 1);
                FillLot(left, right, y + 4, front, old, port, level + 1);
            }
            return;
        }
        const float h = Height(x, y, old, port, level);
        const bool gable = port || (old && Draw() < .55f);
        const bool round = !gable && h > 88 && w > 34 && d > 34 && Draw() < .15f;
        const bool step = !gable && !round && h > 82 && Draw() < .59f;
        const float form = Draw(), tint = Draw(), roof = Draw();
        // The diagonal boulevard and the park leave only the north side within reach.
        // Preserve the open sightline to the south, with taller rooflines opposite.
        const bool acrossOpening = y < 710 && y > 590 &&
            ((x > 1140 && x < 1440) || (x > 1970 && x < 2500));
        float top = std::round(acrossOpening ? std::max(h, 133.f + 11.f*std::sin(x*.033f)) : h);
        // Step down the east side of the west alley toward the north cross street.
        // Apply after the form draws so the surrounding blocks keep their layout.
        if (x > 857 && x < 925 && y > 317 && y < 455)
            top = std::min(top, y < 386 ? 54.f : 66.f);
        // Step down the first gable at the eastbound exit from the west quay.
        if (x > MajorX[1] && x < 1000 && y > 1504 && y < 1560)
            top = std::min(top, 28.f);
        const auto start = parts.size();
        if (gable)
        {
            Box(parts, port || tint < .6f ? Material::Brick : Material::Plaster, x, y, 0, w, d, top * .84f, Solid);
            const auto cap = tint < .55f ? Material::Slate : Material::Copper;
            for (int i = 0; i < 3; ++i)
                Box(parts, cap, x, y, top * (.84f + i * .16f / 3), w, d * (1 - i * .32f), top * .16f / 3, upper);
            plan.Record(port ? SiteKind::Warehouse : SiteKind::Gable, start, x, y);
            return;
        }
        if (round)
        {
            Sliced(parts, lot, top, false);
            plan.Record(SiteKind::Curved, start, x, y);
            return;
        }
        if (step)
            Stepped(parts, lot, top);
        else
        {
            const auto facade = old || (h < 53 && tint < .4f) ? Material::Brick :
                                tint < (h > 82 ? .76f : .34f) ? Material::Glass : Material::Plaster;
            Box(parts, facade, x, y, 0, w, d, top, Solid);
        }
        plan.Record(step ? SiteKind::Stepped : SiteKind::Block, start, x, y);
        if (roof > .39f)
            Box(parts, Material::Slate, x + w * (form - .5f) * .23f, y - d * .077f, top,
                w * (step ? .15f : .21f), d * .21f, std::min(3.f, top * .07f), upper);
    }

    void Block(float x0, float x1, float y0, float y1)
    {
        const float x = (x0 + x1) * .5f, y = (y0 + y1) * .5f;
        if (!IsLand(x, y) && !IsLand(x0, y0) && !IsLand(x1, y1))
            return;
        const bool old = y > River(x) && y < 2350 && x > 930 && x < 1950;
        const bool port = y > River(x) && x < 930;
        const bool westAlleyRunout = x0 == 925 && y0 == 317;
        x0 += RoadWidthX(x0) * .5f + 2;
        x1 -= RoadWidthX(x1) * .5f + 2;
        y0 += RoadWidthY(y0) * .5f + 2;
        y1 -= RoadWidthY(y1) * .5f + 2;
        if (Draw() < .032f && std::abs(y - 710) > 200 && CanBuild({x, y, x1 - x0, y1 - y0}))
        {
            gardens.push_back({(x0 + x1) * .5f, (y0 + y1) * .5f, x1 - x0, y1 - y0});
            return;
        }
        const int nx = (old || Draw() < .7f) && x1 - x0 > 64 && !port ? 2 : 1;
        const int ny = (old || port || Draw() < .67f) && y1 - y0 > 64 ? 2 : 1;
        const float gap = old ? 10.f : 13.f, w = (x1 - x0 + gap) / nx, d = (y1 - y0 + gap) / ny;
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < ny; ++j)
            {
                const float a = x0 + i * w, b = y0 + j * d;
                const float left = a + Draw(0, 2), right = a + w - gap - Draw(0, 2);
                float back = b + Draw(0, 2);
                const float front = b + d - gap - Draw(0, 2);
                // Leave room to finish turning east across the intersection. Keep the next alley intact.
                if (westAlleyRunout && j == 0)
                    back = std::max(back, i == 0 ? 338.f : 336.f);
                FillLot(left, right, back, front, old, port);
            }
    }

    void Gardens()
    {
        // The eight landmarks, wedge and eight flanking towers each consume form, tint and roof.
        for (size_t i = 0; i < 3 * (std::size(landmarks) + 9); ++i)
            Draw();
        for (auto [x, y, w, d] : gardens)
        {
            if (!InPark(x, y))
                Box(parts, Material::Leaf, x, y, 0, w, d, .12f);
            for (int k = 0; k < w * d / 1080; ++k)
            {
                const float a = x - w * .5f + Draw(7, w - 7);
                const float b = y - d * .5f + Draw(7, d - 7);
                if (InPark(a, b) && (std::hypot(a - 2202, b - 912) < 39 ||
                    std::hypot((a - 2110) / 65, (b - 1040) / 92) < 1 ||
                    std::abs(a - 2180) < 12 || std::abs(b - 1000) < 12))
                    continue;
                const float h = Draw(6, 14);
                if (InPark(a, b) && NearParkPlanting(a, b))
                    continue;
                Box(parts, Material::Bark, a, b, 0, .85f, .85f, h * .58f, ToCollisionMask(CollisionLayer::World));
                parts.push_back({Point(a, b, h * .7f), {h * .35f, h * .33f, h * .34f}, Material::Leaf, 0, Shape::Crown});
            }
        }
    }
};

void CentralTower(Plan& plan)
{
    auto& parts = plan.parts;
    const auto start = parts.size();
    const auto [x, y, w, d] = tower;
    Box(parts, Material::Plaster, x, y, 0, w, d, 34, Solid);
    Box(parts, Material::Glass, x, y, 34, 69, 60, 145, upper);
    Box(parts, Material::Glass, x, y, 179, 52, 49, 62, upper);
    Box(parts, Material::Steel, x, y, 241, 41, 39, 12, upper);
    Box(parts, Material::Glass, x, y, 253, 53, 45, 12, upper);
    Box(parts, Material::Plaster, x, y, 265, 27, 25, 10, upper);
    Box(parts, Material::Copper, x, y, 275, 24, 22, 8, upper);
    Box(parts, Material::Copper, x, y, 283, 15, 14, 7, upper);
    Box(parts, Material::Steel, x, y, 290, 7, 7, 8, upper);
    Box(parts, Material::Light, x, y, 298, 3, 3, 2, upper);

    // Launch at (1759, 831) with 7 m of clear deck to the south edge.
    Box(parts, Material::Stone, x, 819.25f, 272, 27, 37.5f, 3, upper);
    for (float side : {-1.f, 1.f})
    {
        const float edge = x + side * 11;
        Beam(parts, Material::Steel, Point(edge, 808, 257), Point(edge, 834, 272), 1);
        Box(parts, Material::Paint, edge, 823, 275, .42f, 28, .025f);
    }

    plan.Record(SiteKind::CentralTower, start, x, y);
    // Opposing faces stay 13 m either side of the flight line as the roofs drop.
    struct Pair { float y, depth, westHeight, eastHeight; };
    constexpr Pair canyon[]{{900, 51, 220, 205}, {954, 40, 188, 183}, {1050, 43, 144, 157}, {1100, 35, 118, 124}};
    for (auto row : canyon)
        for (float side : {-1.f, 1.f})
        {
            const float h = side < 0 ? row.westHeight : row.eastHeight;
            const float cx = x + side * 34;
            Box(parts, row.y == 954 || row.y == 1100 ? Material::Plaster : Material::Glass,
                cx, row.y, 0, 42, row.depth, h, Solid);
            plan.Record(SiteKind::Canyon, parts.size()-1, cx, row.y);
            Box(parts, Material::Steel, cx + side * 4, row.y, h, 12, 11, 3, upper);
        }
}

void ObservationTower(Parts& parts, Plot p, float h, Material shaft)
{
    const auto [x, y, w, d] = p;
    Box(parts, Material::Stone, x, y, 0, w, d, h * .25f, Solid);
    Box(parts, shaft, x, y, h * .25f, w * .67f, d * .67f, h * .47f, upper);
    Box(parts, shaft == Material::Brick ? Material::Steel : Material::Glass,
        x, y, h * .72f, w * 1.15f, d * 1.15f, h * .16f, upper);
    Box(parts, Material::Copper, x, y, h * .88f, w * .9f, d * .9f, h * .06f, upper);
    Box(parts, Material::Copper, x, y, h * .94f, w * .5f, d * .5f, h * .06f, upper);
}

void PlazaBuildings(Plan& plan)
{
    // The climb out of the central bridge curves south along the west side.
    // Stagger the roofs across the cross streets, leaving the mosaic and the
    // full width of the central avenue open all the way to the old town.
    struct Frontage { Plot lot; float height; Material wall; };
    constexpr Frontage buildings[]{
        {{1336, 1348, 20, 46}, 65, Material::Plaster},
        {{1366, 1356, 22, 30}, 54, Material::Glass},
        {{1331, 1412, 24, 44}, 80, Material::Plaster},
        {{1331, 1469, 24, 52}, 89, Material::Glass},
        {{1331, 1553, 24, 80}, 92, Material::Plaster},
        {{1477, 1595, 38, 30}, 69, Material::Plaster},
    };
    for (const auto& [lot, height, wall] : buildings)
    {
        const auto [x, y, w, d] = lot;
        Box(plan.parts, wall, x, y, 0, w, d, height, Solid);
        plan.Record(SiteKind::Block, plan.parts.size() - 1, x, y);
    }

    constexpr Plot east{1545, 1442, 30, 80};
    const auto first = plan.parts.size();
    Stepped(plan.parts, east, 81);
    plan.Record(SiteKind::Stepped, first, east.x, east.y);
}

void Clock(Parts& parts)
{
    ObservationTower(parts, clockTower, 72, Material::Brick);
    for (float side : {-1.f, 1.f})
    {
        const float x = clockTower.x, y = clockTower.y + side * (clockTower.d * .575f + .1f);
        const auto hub = Point(x, y + side * .45f, 57.6f);
        parts.push_back({Point(x, y, 57.6f), {.35f, 4.8f, 4.8f}, Material::Light, 0, Shape::Crown});
        Beam(parts, Material::Slate, hub, Point(x, y + side * .45f, 61.4f), .23f);
        Beam(parts, Material::Slate, hub, Point(x + 2.5f, y + side * .45f, 59), .32f);
    }
}

void Stadium(Parts& parts)
{
    const auto [x, y, w, d] = stadium;
    // Nested runs of seats around an open field. Strip ends follow three concentric ellipses.
    constexpr int count = 21;
    const float depth = d / count;
    for (int i = 0; i < count; ++i)
    {
        const float t = 2 * (i + .5f) / count - 1, cy = y + t * d * .5f;
        const auto chord = [&](float r) { return w * .5f * std::sqrt(std::max(0.f, r * r - t * t)); };
        const float outside = chord(1), seats = chord(.75f), field = chord(.57f);
        if (field > 0)
            Box(parts, Material::Leaf, x, cy, 0, 2 * field, depth, 36, Solid);
        for (float side : {-1.f, 1.f})
        {
            const float cx = x + side * (outside + seats) * .5f;
            Box(parts, Material::Steel, cx, cy, 0, outside - seats, depth, 42, Solid);
            Box(parts, Material::Stone, cx, cy, 42, outside - seats, depth, 3, upper);
            if (seats > 0)
                Box(parts, Material::Brick, x + side * (field + seats) * .5f, cy, 0, seats - field, depth, 38, Solid);
        }
    }
    Box(parts, Material::Paint, x, y, 36, 1.7f, 96, .05f);
}

void FerrisWheel(Parts& parts)
{
    const auto [x, y, w, d] = wheel;
    const auto hub = Point(x, y, 57);
    Box(parts, Material::Steel, x, y, 0, w, d, 2, Solid);
    Box(parts, Material::Light, x, y, 50, 14, 13, 14, upper);
    for (float side : {-1.f, 1.f})
        for (float face : {-1.f, 1.f})
            Beam(parts, Material::Steel, Point(x + side * 26, y + face * 15, 2), Point(x, y + face * 5, 57), 2);
    const auto rim = [&](int i) {
        const float angle = DirectX::XM_2PI * i / 44;
        return Point(x + 51 * std::cos(angle), y, 57 + 51 * std::sin(angle));
    };
    for (int i = 0; i < 44; ++i)
    {
        const auto p = rim(i);
        Beam(parts, Material::Stone, p, rim(i + 1), 1.8f);
        if (i % 2 == 0)
        {
            Beam(parts, Material::Steel, hub, p, .55f);
            parts.push_back({p, {4, 2.5f, 3}, i % 4 ? Material::Brick : Material::Paint, upper});
        }
    }
}
} // namespace

void AppendBuildings(Plan& plan)
{
    auto& parts = plan.parts;
    Districts city{plan,parts};
    for (size_t i = 1; i < std::size(StreetsX); ++i)
        for (size_t j = 1; j < std::size(StreetsY); ++j)
            city.Block(StreetsX[i - 1], StreetsX[i], StreetsY[j - 1], StreetsY[j]);

    CentralTower(plan);
    const auto place = [&](SiteKind kind, const Plot& lot, auto geometry) {
        const auto first = parts.size();
        geometry();
        plan.Record(kind, first, lot.x, lot.y);
    };
    // One last outside facade on the bend between the canyon and the first canal mast.
    const Plot bend{1788,1174,30,46}, wedge{1629,519,90,88};
    place(SiteKind::Stepped, bend, [&]{ Stepped(parts, bend, 97); });
    place(SiteKind::Stepped, west, [&]{ Stepped(parts, west, 140); });
    place(SiteKind::TwinTower, twinA, [&]{ Stepped(parts, twinA, 180, true); });
    place(SiteKind::TwinTower, twinB, [&]{ Stepped(parts, twinB, 158, true); });
    constexpr Plot gallery{3085,638,93,15};
    place(SiteKind::SkyGallery, gallery, [&]{
        Box(parts, Material::Steel, gallery.x, gallery.y, 85, gallery.w, gallery.d, 11, upper);
    });
    place(SiteKind::Stepped, south, [&]{ Stepped(parts, south, 152); });
    place(SiteKind::Clock, clockTower, [&]{ Clock(parts); });
    place(SiteKind::Observatory, lookout, [&]{ ObservationTower(parts, lookout, 92, Material::Glass); });
    place(SiteKind::Beacon, lighthouse, [&]{ ObservationTower(parts, lighthouse, 49, Material::Plaster); });
    place(SiteKind::Curved, wedge, [&]{ Sliced(parts, wedge, 118, true); });
    place(SiteKind::Stadium, stadium, [&]{ Stadium(parts); });
    place(SiteKind::Wheel, wheel, [&]{ FerrisWheel(parts); });
    city.Gardens();
    PlazaBuildings(plan);
    for (const auto& [lot, height] : parkTowers)
        place(SiteKind::Observatory, lot, [&]{ ObservationTower(parts, lot, height, Material::Glass); });
    for (const auto& [lot, height] : canalBeacons)
        place(SiteKind::Beacon, lot, [&]{ ObservationTower(parts, lot, height, Material::Plaster); });
    const auto plant = [&](const TallElm& tree)
    {
        const auto [x, y, h] = tree;
        const auto first = parts.size();
        const float trunk = .05f * h;
        Box(parts, Material::Bark, x, y, 0, trunk, trunk, h * (5.5f / 9.67f), Solid);
        // Only the trunk blocks flight. Wires can catch the interior of the crown.
        parts.push_back({Point(x, y, h * .66f), {h * .145f, h * .27f, h * .145f}, Material::Leaf,
            ToCollisionMask(CollisionLayer::WireAnchor), Shape::Crown});
        plan.Record(SiteKind::ParkElm, first, x, y);
    };
    for (const auto& tree : parkTrees) plant(tree);
    for (const auto& tree : canalElms) plant(tree);
}
} // namespace PortIsland
