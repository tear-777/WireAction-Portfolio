#include "PortCityLayout.h"
#include "PortIsland.h"
#include <algorithm>
#include <cmath>

namespace
{
using HarborIsland::Material;
using HarborIsland::Part;
using HarborIsland::Shape;
using DirectX::XMFLOAT3;
using DirectX::XM_PI;
using DirectX::XM_PIDIV2;

using namespace CityModel;
using Model = CityModel::Id;

constexpr float boulevardSouth = 710, alleyEast = 852.5f;
constexpr float boulevardStart = 446, boulevardEnd = 1272;
constexpr float sidewalk = .175f; // The carriageway sits 15 cm below the origin of each tile.

// The asphalt is only 25 mm above the ground plane. At long range both
// surfaces quantize to the same depth. Cut out the paving under the road
// on the CPU instead of biasing the depth of the whole street towards the eye.
void CutGround(PortCityLayout& layout, std::span<const Part> parts, bool eastWest, float axis,
               float from, float to, float width)
{
    const float half = width * .5f - .1f; // retain a seam under each sidewalk
    const auto low = PortIsland::Point(eastWest ? from : axis-half, eastWest ? axis-half : from, 0);
    const auto high = PortIsland::Point(eastWest ? to : axis+half, eastWest ? axis+half : to, 0);
    auto split = [&](const Part& strip)
    {
        if (strip.material != Material::Stone || strip.center.y != -2.5f || strip.half.y != 2.5f)
            return false;
        const auto p = strip.center, h = strip.half;
        const float x0 = p.x-h.x, x1 = p.x+h.x, z0 = p.z-h.z, z1 = p.z+h.z;
        const float xa = std::max(x0,low.x), xb = std::min(x1,high.x);
        const float za = std::max(z0,low.z), zb = std::min(z1,high.z);
        if (xa >= xb || za >= zb) return false;
        auto keep = [&](float a, float b, float c, float d)
        {
            if (b <= a || d <= c) return;
            layout.pavement.push_back({{(a+b)*.5f,p.y,(c+d)*.5f}, {(b-a)*.5f,h.y,(d-c)*.5f},
                                       Material::Stone,0});
        };
        keep(x0,xa,z0,z1);
        keep(xb,x1,z0,z1);
        keep(xa,xb,z0,za);
        keep(xa,xb,zb,z1);
        return true;
    };
    // Cross streets may further split a strip left over from an earlier cut.
    for (size_t i=layout.pavement.size(); i>0; --i)
    {
        const Part part = layout.pavement[i-1];
        if (split(part))
        {
            layout.pavement[i-1] = layout.pavement.back();
            layout.pavement.pop_back();
        }
    }
    for (size_t i=0; i<parts.size(); ++i)
        if (!layout.replaced[i] && split(parts[i])) layout.replaced[i] = true;
}

// Two sheltered walks flank the forecourt of the west landmark. Leave
// the central entrance and the diagonal from the street open for low flight.
void Forecourt(PortCityLayout& layout)
{
    auto put = [&](Model model, float east, float south, float scale, float angle)
    {
        const float floor = south < 757 ? sidewalk : 0;
        layout.objects.push_back({model, PortIsland::Point(east,south,floor), {scale,scale,scale}, angle});
    };
    for (float sign : {-1.f,1.f})
    {
        for (int i=0; i<4; ++i)
        {
            const float east = 725 + sign*(15 + 10*i);
            put(i%2 ? Linden : Zelkova, east, 744, .85f, sign*XM_PIDIV2);
            if (i%2==0) put(Lantern, east+sign*5, 744, .8f, 0);
        }
        put(GardenSeat,725+sign*22,738,.93f,-XM_PIDIV2);
        put(GardenSeat,725+sign*35,750,.97f,XM_PIDIV2);
        for (int i=0; i<7; ++i)
        {
            const float south = 755 + 11.f*i;
            put(ColumnTree, 725+sign*45, south, .97f, 0);
            if (i%2==0) put(Lantern, 725+sign*45, south+5, .88f, XM_PIDIV2);
        }
    }
}

// Lay the paving from one corner to the next. Neither street paint nor
// pavement covers a side road. Only the landmark forecourt is six rows deep.
void PaveBlock(PortCityLayout& layout, float from, float to, float side, int rows)
{
    const int count = static_cast<int>(std::round((to-from)/12));
    const float width = (to-from)/count;
    for (int i=0; i<count; ++i)
        for (int j=0; j<rows; ++j)
        {
            const auto p = PortIsland::Point(from+(i+.5f)*width, boulevardSouth+side*(25+4*j), sidewalk);
            layout.objects.push_back({Apron,p,{width/12,1,1},side*XM_PIDIV2});
        }
}

// Each shop is 13.2 m wide and projects 3 m from a back-wall origin. Anchor
// to the building footprint so a change to the street setback moves the shop.
void Shopfronts(PortCityLayout& layout, const PortIsland::Plan& plan)
{
    using PortIsland::SiteKind;
    constexpr Model shops[]{Coffee,Outfitter,Books};
    for (const auto& site : plan.sites)
    {
        if (site.kind != SiteKind::Stepped && site.kind != SiteKind::Block) continue;
        if (site.east < boulevardStart || site.east > boulevardEnd) continue;
        const float side = site.south < boulevardSouth ? -1.f : 1.f;
        const auto h = plan.parts[site.begin].half;
        const float edge = std::abs(site.south-boulevardSouth) - h.x;
        if (edge < 25.5f || edge > 27 || h.z < 17) continue;
        const int address = static_cast<int>(site.east/30) + (side > 0 ? 1 : 0);
        auto put = [&](float offset, bool sign)
        {
            const float east = site.east+offset;
            // Keep the launch supports at 640 and both ends of the art pass clear.
            const float halfWidth = sign ? .7f : 6.6f;
            if (east-halfWidth < boulevardStart || east+halfWidth > boulevardEnd ||
                std::abs(east-640) < 9+halfWidth) return;
            // Stagger the three shop colours across the avenue, roughly once per lot.
            constexpr float pitch = 38;
            const int bay = static_cast<int>((east-boulevardStart+5)/pitch);
            const Model model = sign ? Totem : shops[(bay+(side>0 ? 1 : 0))%3];
            const float distance = sign ? 23.92f : edge+.4f;
            const float yaw = sign ? (side<0 ? 0.f : XM_PI) : side*XM_PIDIV2;
            const auto p = PortIsland::Point(east, boulevardSouth+side*distance, sidewalk);
            layout.objects.push_back({model,p,{1,1,1},yaw});
        };
        // Retain a view of the original lobby. Wide frontages get a pair of
        // shop windows on either side of the entrance.
        const float offset = h.z-9.f;
        const float end = address%2 ? -offset : offset;
        put(end,false);
        if (h.z > 38 || address%3 == 1)
            put(-end,false);
        if (address%2==0)
            put(0,true);
    }
}

// Stopped vehicles are scenery. Keep both directions' inner lanes open and
// clear a bay in the existing line of trees wherever a shelter goes.
struct StopSite { float east, side; bool occupied; };
constexpr StopSite stops[]{{589,1,false},{715,-1,true},{748,1,false},
                           {987,-1,false},{1112,1,true},{1235,-1,false}};

bool NearShelter(float station, float side, float margin)
{
    for (const auto& stop : stops)
        if (side==stop.side && std::abs(station-stop.east) < margin) return true;
    return false;
}

void Transit(PortCityLayout& layout)
{
    constexpr float asphalt = sidewalk-.15f;
    auto park = [&](Model model, float east, float side)
    {
        const auto p = PortIsland::Point(east, boulevardSouth+side*12.72f, asphalt);
        layout.objects.push_back({model,p,{1,1,1},side*XM_PIDIV2});
    };
    for (auto stop : stops)
    {
        const auto p = PortIsland::Point(stop.east, boulevardSouth+stop.side*19.16f, sidewalk);
        layout.objects.push_back({BusStop,p,{1,1,1},stop.side*XM_PIDIV2});
        if (stop.occupied) park(Bus,stop.east+stop.side,stop.side);
    }
    struct Vehicle { Model model; float east, side; };
    constexpr Vehicle vehicles[]{
        {Compact,466,-1},{Sedan,481,1},{Van,504,-1},{Compact,511,1},
        {Van,570,1},{Sedan,596,-1},{Compact,604,-1},{Sedan,618,1},
        {Sedan,693,1},{Compact,704,1},{Van,736,-1},{Sedan,762,-1},
        {Compact,819,-1},{Van,884,1},{Sedan,892,-1},
        {Sedan,966,1},{Compact,977,1},{Van,1011,1},{Sedan,1026,-1},{Compact,1033,-1},
        {Compact,1091,-1},{Van,1137,-1},{Sedan,1151,1},
        {Van,1211,-1},{Sedan,1223,1},{Compact,1256,1},{Sedan,1262,-1}
    };
    for (auto v : vehicles) park(v.model,v.east,v.side);
    // Cars waiting at red on the cross streets face the stop line.
    constexpr Vehicle waiting[]{
        {Van,538,-1},{Compact,538,1},{Compact,789,-1},{Sedan,789,1},
        {Sedan,925,-1},{Compact,925,1},{Van,1060,1},{Sedan,1180,-1},{Van,1180,1}
    };
    for (auto v : waiting)
    {
        const auto p = PortIsland::Point(v.east-v.side*2.05f, boulevardSouth+v.side*28.7f, asphalt);
        layout.objects.push_back({v.model,p,{1,1,1},v.side>0 ? XM_PI : 0.f});
    }
}

// Split only the ground-level axial strips from PortTerrain::Street. Bridges,
// diagonal beams, launch paint and the continuous ground collider stay in place.
void CutRoad(PortCityLayout& layout, std::span<const Part> parts, bool eastWest, float axis, float from, float to)
{
    CutGround(layout, parts, eastWest, axis, from, to,
              eastWest ? PortIsland::RoadWidthY(axis) : PortIsland::RoadWidthX(axis));
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& part = parts[i];
        if (part.shape != Shape::Box || (part.material != Material::Road && part.material != Material::Paint) ||
            part.center.y < 0 || part.center.y > .1f || (part.half.z > part.half.x) != eastWest)
            continue;
        if ((eastWest ? part.center.x + 1400 : part.center.z + 2000) != axis) continue;
        const float center = eastWest ? part.center.z + 2000 : part.center.x + 1400;
        const float half = eastWest ? part.half.z : part.half.x;
        if (center + half <= from || center - half >= to) continue;
        layout.replaced[i] = true;
        const auto keep = [&](float a, float b) {
            if (b <= a) return;
            Part piece = part;
            (eastWest ? piece.center.z : piece.center.x) += (a + b) * .5f - center;
            (eastWest ? piece.half.z : piece.half.x) = (b - a) * .5f;
            layout.pavement.push_back(piece);
        };
        keep(center - half, from);
        keep(to, center + half);
    }
}

struct Road
{
    PortCityLayout& layout;
    bool alley;

    // The local +Z direction of each kit piece points east on the boulevard and
    // north in the alley. Station is measured east or south on the island plan.
    void Put(Model model, float station, float right = 0, float yaw = 0, XMFLOAT3 scale = {1,1,1}) const
    {
        const auto position = alley ? PortIsland::Point(alleyEast + right, station, sidewalk)
                                    : PortIsland::Point(station, boulevardSouth + right, sidewalk);
        layout.objects.push_back({model, position, scale, yaw - (alley ? XM_PIDIV2 : 0.f)});
    }

    void Straight(float from, float to) const
    {
        // Fit a whole number of nominal 24 m tiles between the crosswalks.
        const int count = static_cast<int>(std::round((to - from) / 24));
        if (count <= 0) return;
        const float length = (to - from) / count;
        for (int i = 0; i < count; ++i)
            Put(alley ? Alley : Boulevard, from + (i + .5f) * length, 0, 0, {1,1,length / 24});

        // Leave the tree beds entirely inside the raised sidewalk at both ends.
        if (!alley && from == boulevardStart) from += 3;
        if (!alley && to == boulevardEnd) to -= 3;
        const int intervals = static_cast<int>(std::round((to - from) / (alley ? 17.5f : 10.4f)));
        const float step = (to - from) / intervals;
        for (float side : {-1.f,1.f})
        {
            for (int i = 0; i <= intervals; ++i)
            {
                const float at = from + step * i;
                const int phase = i + (side > 0 ? 2 : 0);
                constexpr float variation[]{.97f,1.f,.93f,.89f,.95f};
                const float height = variation[phase % 5];
                const float width = height * (alley ? .79f : .945f);
                // Keep the west launch walkway and its glass supports clear.
                if (alley || (std::abs(at - 640) > 13 && !NearShelter(at,side,6.4f)))
                {
                    const Model tree = alley ? ColumnTree : (phase % 5 == 0 || phase % 5 == 3) ? Zelkova : Linden;
                    Put(tree, at, side * (alley ? 5.08f : 19.39f), phase % 3 == 1 ? XM_PI : 0.f,
                        {width,height,width});
                }
                if (i == intervals) continue;
                if (alley)
                    Put(Lantern, at + 4.65f, side * 4.335f);
                else if (i % 2 == 0 && std::abs(at + step * .5f - 640) > 11 &&
                         !NearShelter(at+step*.5f,side,3.2f))
                    Put(ArmLight, at + step * .5f, side * 17.91f, side < 0 ? 0.f : XM_PI);
            }
        }
    }

    void Junction(Model model, float center, float stretch = 1) const
    {
        Put(model, center, 0, 0, {1,1,stretch});
        const float a = alley ? 3.8f : 17.f;
        const float b = model == BoulevardAvenue ? 12.9f : model == BoulevardAlley ? 3.8f : 4.2f;
        for (float sign : {-1.f,1.f})
        {
            // The far-side signal faces approaching traffic, with the arm over the lane.
            const auto at = [&](float offset) { return center + (alley ? -sign : sign) * (b + offset) * stretch; };
            const float facing = sign > 0 ? 0.f : XM_PI;
            Put(MainSignal, at(8.2f), -sign * (a + (alley ? 2.43f : 1.02f)), facing);
            if (!alley && (center == 663 || center == 925 || center == 1180))
                Put(CitySign,at(8.2f),-sign*(a+1.02f),facing);
            Put(SideSignal, at(.83f), sign * (a + 7.94f), sign * XM_PIDIV2);
            for (float side : {-1.f,1.f})
            {
                Put(Walk, at(2.18f), side * (a + (alley ? 2.37f : 6.98f)), facing);
                Put(Wait, at(6.94f), side * (a + 2.25f), side * XM_PIDIV2);
            }
            if (model == BoulevardAlley) continue; // The other run connects here.
            // Continue both arms by one tile into the original road grid.
            const float x = (alley ? 19.f : 35.5f) + 12;
            Put(model == BoulevardAvenue ? Avenue : Street, center, sign * x, XM_PIDIV2, {stretch,1,1});
        }
    }
};
} // namespace

void PortCityLayout::AppendWestStreets(const PortIsland::Plan& plan)
{
    const auto& parts = plan.parts;
    auto& layout = *this;
    // Remove the paving below the full length of each street, including the
    // stretches outside the western kit. Bridge decks and inclines stay intact.
    for (const auto& p : parts)
    {
        if (p.material != Material::Road || p.shape != Shape::Box || p.center.y >= .1f) continue;
        const bool along = p.half.z > p.half.x;
        const float axis = along ? p.center.x + 1400 : p.center.z + 2000;
        const float centre = along ? p.center.z + 2000 : p.center.x + 1400;
        const float half = along ? p.half.z : p.half.x;
        CutGround(layout, parts, along, axis, centre - half, centre + half, 2 * (along ? p.half.x : p.half.z));
    }
    Forecourt(layout);
    Shopfronts(layout,plan);
    Transit(layout);

    const Road boulevard{layout, false}, alley{layout, true};
    CutRoad(layout, parts, true, boulevardSouth, boulevardStart, boulevardEnd);
    float previous = boulevardStart;
    float curbStart = boulevardStart;
    for (float east : {538.f,663.f,789.f,alleyEast,925.f,1060.f,1180.f})
    {
        const Model model = east == alleyEast ? BoulevardAlley : east == 925 ? BoulevardAvenue : BoulevardStreet;
        const float half = model == BoulevardAlley ? 19.5f : model == BoulevardAvenue ? 29.f : 20.f;
        const float curb = east == alleyEast ? 6.5f : PortIsland::RoadWidthX(east)*.5f;
        for (float side : {-1.f,1.f})
            PaveBlock(layout,curbStart,east-curb,side,east==789 && side>0 ? 6 : 1);
        curbStart = east+curb;
        boulevard.Straight(previous, east - half);
        boulevard.Junction(model, east);
        if (east != alleyEast)
            CutRoad(layout, parts, false, east, boulevardSouth - 59.5f, boulevardSouth + 59.5f);
        previous = east + half;
    }
    boulevard.Straight(previous, boulevardEnd);
    for (float side : {-1.f,1.f}) PaveBlock(layout,curbStart,boulevardEnd,side,1);

    CutGround(layout, parts, false, alleyEast, 296, 883, 13);
    previous = 296;
    for (float south : {317.f,455.f,581.f,boulevardSouth,862.f})
    {
        const float stretch = PortIsland::RoadWidthY(south) / 15;
        const float half = south == boulevardSouth ? 36.f : 21.f * stretch;
        alley.Straight(previous, south - half);
        if (south != boulevardSouth)
        {
            alley.Junction(AlleyStreet, south, stretch);
            CutRoad(layout, parts, true, south, alleyEast - 43, alleyEast + 43);
        }
        previous = south + half;
    }
}
