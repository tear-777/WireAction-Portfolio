#include "HarborIsland.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace HarborIsland
{
namespace
{
constexpr CollisionMask world = ToCollisionMask(CollisionLayer::World);
constexpr CollisionMask anchor = world | ToCollisionMask(CollisionLayer::WireAnchor);
constexpr CollisionMask surface = anchor | ToCollisionMask(CollisionLayer::CompositeSurface);
constexpr float halfChannel = 43, central = 40, estuary = -735, eastBridge = 830, towerZ = 690;
constexpr Bridge centralBridge{central, 19.f, 6.f, false}, estuaryBridge{estuary, 29.f, 8.f, true},
                 eastCrossing{eastBridge, 25.f, 6.f, false};
constexpr const Bridge* bridges[]{&centralBridge, &estuaryBridge, &eastCrossing};
constexpr int rampSteps = 48;
constexpr float tread = 1.45f;
constexpr float plazaFront = 660.f, plazaBack = 750.f, plazaRoadHalf = 5.f;
constexpr float waterfrontSquareX = 721.f, waterfrontStreetZ = 272.f;
constexpr float turnRoofHeight = 111.f;
constexpr float turnRoofHalfWidth = 12.f, turnRoofHalfDepth = 10.f, turnRoofZ = towerZ + 98.f;
float turnRoofX() { return Avenue(towerZ) + 14.f; }

Part roofSlab(float x, float z, float hx, float hz, float height)
{
    return {{x, height + .35f, z}, {hx + .22f, .35f, hz + .22f}, Material::Stone, surface};
}

Gate underBridge(const Bridge& bridge, float height, const char* name, bool pairedLights = false)
{
    return {{River(bridge.z), height, bridge.z}, 36.5f, name, GateKind::UnderBridge,
            bridge.deckY - Bridge::deckHalfHeight - .95f, &bridge, 0.f, pairedLights};
}
Gate airArc(XMFLOAT3 center, float halfWidth, const char* name, XMFLOAT3 approach)
{
    return {center, halfWidth, name, GateKind::AirArc, 0.f, nullptr,
            std::atan2(center.x - approach.x, center.z - approach.z)};
}
float bank(float z)
{
    return River(z) + halfChannel;
}
float limit(float z)
{
    return 763.f * std::sqrt((std::max)(0.f, 1.f - z * z / (1190.f * 1190.f)));
}
float riseX(float z)
{
    return River(z) - 62.f - (std::clamp)((z - 257.f) / 427.f, 0.f, 1.f) * 333.f;
}
float riseY(float z)
{
    return 18.f + std::clamp((z - 257.f) / 427.f, 0.f, 1.f) * 126.f;
}
float pillarX()
{
    return bank(-538) + 29;
}
// A low, flat roof on the outbound tangent from the warehouse turning pillar.
constexpr float relayRoofZ = -494.f, relayRoofHeight = 24.f;
float relayRoofX()
{
    return bank(relayRoofZ) + 108.f;
}

struct Builder
{
    std::vector<Part> parts;
    struct Footprint
    {
        float x, z, hx, hz;
    };
    std::vector<Footprint> plots;
    void box(float x, float y, float z, float hx, float hy, float hz, Material mat, CollisionMask mask = 0,
             bool detail = false)
    {
        parts.push_back({{x, y, z}, {hx, hy, hz}, mat, mask, Shape::Box, detail});
    }
    void beam(XMFLOAT3 a, XMFLOAT3 b, float r, Material m)
    {
        XMFLOAT3 d{b.x - a.x, b.y - a.y, b.z - a.z};
        parts.push_back({{(a.x + b.x) * .5f, (a.y + b.y) * .5f, (a.z + b.z) * .5f},
                         {std::abs(d.x) * .5f + r, std::abs(d.y) * .5f + r, std::abs(d.z) * .5f + r},
                         m,
                         0,
                         Shape::Beam,
                         false,
                         d});
    }
    bool free(float x, float z, float hx, float hz) const
    {
        for (const auto &p : plots)
            if (std::abs(p.x - x) < p.hx + hx + 2 && std::abs(p.z - z) < p.hz + hz + 2)
                return false;
        return true;
    }
    bool building(float x, float z, float hx, float hz, float h, Material mat)
    {
        if (!free(x, z, hx, hz))
            return false;
        plots.push_back({x, z, hx, hz});
        box(x, h * .5f, z, hx, h * .5f, hz, mat, anchor);
        parts.push_back(roofSlab(x, z, hx, hz, h));
        if (mat == Material::Glass || h > 55)
        {
            const float cap = (std::min)(8.f, h * .08f);
            box(x, h + .7f + cap * .5f, z, hx * .71f, cap * .5f, hz * .76f, mat, surface);
        }
        else
        {
            box(x + hx * .3f, h + 1.48f, z + hz * .14f, hx * .41f, .78f, hz * .32f, Material::Slate, surface);
            if (mat == Material::Brick)
            {
                box(x + hx * .64f, h + 2.2f, z + hz * .61f, .52f, 1.5f, .52f, mat, surface);
                box(x - hx - .77f, 3.8f, z, 1, .19f, hz * .65f, Material::Copper, surface);
            }
        }
        return true;
    }
    void tree(float x, float z, float height)
    {
        box(x, height * .3f, z, .46f, height * .3f, .46f, Material::Bark, world);
        parts.push_back({{x, height * .73f, z}, {2.5f, height * .29f, 2.7f}, Material::Leaf, 0, Shape::Crown});
    }
    void bridge(const Bridge& site)
    {
        const float z = site.z, roadY = site.deckY, w = site.halfDepth, x = River(z);
        const bool suspension = site.suspension;
        // Retain the full width of the steps and a landing on both banks.
        if (suspension)
            plots.push_back({x, z, halfChannel + 14 + rampSteps * tread + 5, w + 1});
        box(x, roadY, z, halfChannel + 14, Bridge::deckHalfHeight, w, Material::Steel, anchor);
        parts.back().bridgeDeck = true;
        for (float side : {-1.f, 1.f})
        {
            const float pier = x + side * Bridge::pierOffset;
            for (float edge : {-w, w})
            {
                const float top = roadY + (suspension ? 20 : 9);
                box(pier, (top - 2) * .5f, z + edge, 1.25f, (top + 2) * .5f, Bridge::pierHalfDepth, Material::Copper, anchor);
                box(pier, .5f, z + edge, 2.1f, 2.5f, 2.15f, Material::Stone, surface);
                for (int i = 0; i < 7; i++)
                {
                    const float u = i / 7.f, v = (i + 1) / 7.f;
                    const auto Y = [&](float t) {
                        return suspension ? roadY + 4 + 16 * t * t : roadY + 9 + 7 * (1 - t * t);
                    };
                    const float A = x + side * Bridge::pierOffset * u, B = x + side * Bridge::pierOffset * v;
                    beam({A, Y(u), z + edge}, {B, Y(v), z + edge}, suspension ? .26f : .54f, Material::Copper);
                    box(B, (Y(v) + roadY + 1) * .5f, z + edge, .16f, (Y(v) - roadY - 1) * .5f, .16f,
                        Material::Copper);
                }
            }
            // Walkable stepped approaches sit on the banks and leave the water span open.
            for (int i = 0; i < rampSteps; i++)
            {
                float h = (roadY + Bridge::deckHalfHeight) * (rampSteps - i) / rampSteps;
                box(x + side * (halfChannel + 14 + (i + .5f) * tread), h * .5f, z, tread * .5f, h * .5f, w,
                    Material::Stone, suspension ? world | ToCollisionMask(CollisionLayer::StairTread) : world);
            }
        }
    }
    void towerSquare(float x)
    {
        const float left = x - 40.f, right = x + 36.f;
        const float middle = (plazaFront + plazaBack) * .5f;
        const float halfLength = (plazaBack - plazaFront) * .5f;
        auto street = [&](float cx, float cz, float hx, float hz) {
            box(cx, .022f, cz, hx, .02f, hz, Material::Road);
            plots.push_back({cx, cz, hx, hz});
        };
        for (float z : {plazaFront, plazaBack})
            street((left+right)*.5f, z, (right-left)*.5f + plazaRoadHalf, plazaRoadHalf);
        for (float lane : {left, right})
        {
            street(lane, middle, plazaRoadHalf, halfLength - plazaRoadHalf);
            for (float z = plazaFront + 12; z < plazaBack - 6; z += 12)
                box(lane, .055f, z, .13f, .012f, 2, Material::Paint, 0, true);
        }
        box((left+right)*.5f, .018f, middle, (right-left)*.5f - plazaRoadHalf, .012f,
            halfLength - plazaRoadHalf, Material::Stone);
    }
    void crane(float z, float side)
    {
        const float shore = River(z) + side * (halfChannel + 2), tip = shore - side * 20;
        box(shore, 8, z, 1.3f, 8, 1.35f, Material::Copper, anchor);
        box((shore + tip) * .5f, 15.1f, z, 10.9f, .94f, 1.6f, Material::Steel, surface);
        beam({shore, 7, z}, {tip + side * 2, 14.4f, z}, .37f, Material::Copper);
        box(tip, 13.4f, z, .66f, .8f, .73f, Material::Paint, surface);
        // Give a level shot from mid-flight a real attachment above the low loading arm.
        // Leave both bridge approaches clear for a swing under the deck.
        if (z > estuary + 80.f && z < central - 80.f) {
            constexpr float top = 33.f;
            box(shore, (16.f + top) * .5f, z, 1.f, (top - 16.f) * .5f, 1.f, Material::Copper, anchor);
            box((shore + tip) * .5f, top, z, 10.9f, .8f, 1.35f, Material::Steel, surface);
            beam({shore, top - 8.f, z}, {tip + side * 2.f, top - .8f, z}, .37f, Material::Copper);
        }
    }
};
} // namespace
float River(float z)
{
    return 35.f + 31.f * std::sin(z / 244.f) + 13.f * std::sin(z / 109.f);
}
float Avenue(float z)
{
    return -337.f + 29.f * std::sin(z / 237.f);
}
const Part& TowerTerraceDeck()
{
    static const Part deck{{Avenue(towerZ), 149.7f, towerZ - 25.f}, {17.f, 1.f, 15.f},
                           Material::Stone, surface};
    return deck;
}
bool NearBridge(const XMFLOAT3 &p)
{
    for (const Bridge* site : bridges)
        if (std::abs(p.z - site->z) < 78 && std::abs(p.x - River(site->z)) < halfChannel + 28)
            return true;
    return false;
}
void EaseCanalSwingDescent(const XMFLOAT3& feet, XMFLOAT3& velocity)
{
    const float clearance = feet.y - WaterSurfaceY;
    if (velocity.y >= 0.f || clearance <= 0.f || clearance > 20.f ||
        feet.z < estuary - 110.f || feet.z > central + 90.f ||
        std::abs(feet.x - River(feet.z)) >= halfChannel ||
        std::hypot(velocity.x, velocity.z) < 8.f) return;

    // Allow a deeper arc as long as the taut wire has room to arrest the fall.
    constexpr float braking = 30.f, clearanceAtBottom = 2.f;
    const float room = (std::max)(0.f, clearance - clearanceAtBottom);
    velocity.y = (std::max)(velocity.y, -std::sqrt(2.f * braking * room));
}
void EaseEastBridgeDescent(const XMFLOAT3& feet, XMFLOAT3& velocity, float dt)
{
    const float dz = eastCrossing.z - feet.z;
    if (dt <= 0.f || std::abs(dz) > 100.f || std::abs(velocity.z) < 5.f) return;
    const float timeToSpan = dz / velocity.z;
    if (timeToSpan < -eastCrossing.halfDepth / std::abs(velocity.z) || timeToSpan > 1.8f) return;
    const float openHalf = Bridge::pierOffset - 3.f;
    const float center = River(eastCrossing.z);
    if (std::abs(feet.x - River(feet.z)) > openHalf ||
        std::abs(feet.x + velocity.x * timeToSpan - center) > openHalf) return;

    // Leave clearance for the brief free-flight interval between two shots.
    // Limit the descent rate as the water approaches; the bridge wire owns the upswing.
    const float clearance = feet.y - WaterSurfaceY;
    const float verticalLimit = std::clamp((6.f - clearance) * 1.5f, -22.f, 6.f);
    if (clearance < 18.f && velocity.y < verticalLimit)
        velocity.y = (std::min)(verticalLimit, velocity.y + 65.f * dt);
}
XMFLOAT3 RooftopAscentPoint(float progress)
{
    const float t = std::clamp(progress, 0.f, 1.f);
    // Enter along the east facade, then bend towards the lip of the higher roof.
    return {Avenue(towerZ) + 68.f - 12.f*t - 45.f*t*t,
            99.f + 29.f*t, towerZ - 16.f + 134.f*t - 26.f*t*t};
}
Part RooftopAscentDeck()
{
    return roofSlab(turnRoofX(), turnRoofZ, turnRoofHalfWidth, turnRoofHalfDepth, turnRoofHeight);
}
Course GetCourse(int stage)
{
    static const XMFLOAT3 plazaStart{River(-233) - 55, .025f, -233};
    static const Gate plazaBridge = underBridge(centralBridge, 12.f, "中央橋の下", true);
    static const XMFLOAT3 turn{bank(257) - 8, 25, 257};
    static const Gate plaza[] = {
        airArc({River(-140) - 60, 13, -140}, 13.f, "運河沿いの並木道", plazaStart),
        plazaBridge,
        airArc(turn, 22.f, "河岸通りへの曲がり口", plazaBridge.center),
        airArc({waterfrontSquareX, 28, waterfrontStreetZ}, 21.f, "海辺の広場", turn)};
    static const Gate quay[] = {
        underBridge(estuaryBridge, 14.f, "河口大橋の下"),
        {{bank(-620) + 2, 26, -620}, 28, "倉庫の屋根"},
        {{pillarX() + 14, 38, -538}, 25, "旋回柱"},
        {{relayRoofX(), relayRoofHeight + 15.f, relayRoofZ}, 14.f, "旋回先の荷さばき棟"},
        {{394, 40, -319}, 32, "港奥の交差点"},
        {{450, 36, -926}, 32, "南通り"},
        {{bank(-756) + 112, 19, -756}, 36, "港の広場"}};
    static const Gate circuit[] = {
        {{Avenue(493), 100, 493}, 40, "高層街"},
        {{Avenue(70), 96, 70}, 43, "西大通り"},
        {{Avenue(-490), 85, -490}, 46, "西の高層街"},
        {{River(-837) - 38, 46, -837}, 41, "河口への降下"},
        underBridge(estuaryBridge, 16.f, "河口大橋の下"),
        {{River(-460), 18, -460}, 39, "運河"},
        underBridge(centralBridge, 11.f, "中央橋の下"),
        {{riseX(350), 51, 350}, 39, "段状の屋上"},
        {{riseX(540), 98, 540}, 45, "塔への登り道"},
        {RooftopAscentPoint(0), 26, "塔の東の屋上"},
        {RooftopAscentPoint(1), 23, "高層街の折り返し", GateKind::RooftopAscent, turnRoofHeight + .7f},
        {{Avenue(towerZ) - 45, 149, towerZ + 2}, 24, "塔の西側面"},
        {{Avenue(towerZ), 153, towerZ - 27}, 16, "塔のテラス", GateKind::Terrace, 150.6f}};
    if (stage == 3)
        return {{Avenue(towerZ), 150.72f, towerZ - 27}, 180, circuit};
    if (stage == 2)
        return {{River(-840) - 56, 0.025f, -840}, 17, quay};
    return {plazaStart, 0, plaza};
}
bool Crosses(const Gate &g, const XMFLOAT3 &a, const XMFLOAT3 &b)
{
    const XMFLOAT3 d{b.x - a.x, b.y - a.y, b.z - a.z}, p{g.center.x - a.x, g.center.y - a.y, g.center.z - a.z};
    if (g.kind == GateKind::AirArc) {
        const float nx = std::sin(g.heading), nz = std::cos(g.heading);
        const float start = -p.x * nx - p.z * nz;
        const float end = (b.x - g.center.x) * nx + (b.z - g.center.z) * nz;
        if (!((start < 0.f && end >= 0.f) || (start > 0.f && end <= 0.f))) return false;
        const float t = start / (start - end);
        const float lateral = (d.x * t - p.x) * nz - (d.z * t - p.z) * nx;
        constexpr float edgeAllowance = .65f;
        const float u = lateral / (g.radius + edgeAllowance);
        const float v = (d.y * t - p.y) / (g.AirHalfHeight() + edgeAllowance);
        return u*u + v*v <= 1.f;
    }
    // Only a forward crossing through the opening clears a bridge.
    if (g.kind == GateKind::UnderBridge)
    {
        if (a.z >= g.center.z || b.z < g.center.z)
            return false;
        const float t = (g.center.z - a.z) / d.z;
        const float y = std::lerp(a.y, b.y, t);
        const float dx = std::lerp(a.x, b.x, t) - g.center.x;
        return y > WaterSurfaceY && y <= g.passageHeight && std::abs(dx) <= g.radius;
    }
    const float lengthSquared = d.x*d.x + d.y*d.y + d.z*d.z;
    auto touchesRegion = [&](float first, float last) {
        if (first > last) return false;
        const float t = lengthSquared > .000001f ?
            std::clamp((p.x*d.x + p.y*d.y + p.z*d.z)/lengthSquared, first, last) : first;
        const float x=p.x-t*d.x, y=p.y-t*d.y, z=p.z-t*d.z;
        return x*x + y*y + z*z <= g.radius*g.radius;
    };
    if (g.kind == GateKind::Region) return touchesRegion(0.f, 1.f);

    // The player position is at the feet. On the open side of the lip, a torso crossing
    // roof level also counts. Underneath the slab the feet must still clear the deck.
    auto clipAbove = [](float start, float end, float threshold, float& first, float& last) {
        if (start < threshold && end < threshold) return false;
        if (start < threshold) first = (std::max)(first, (threshold-start)/(end-start));
        if (end < threshold) last = (std::min)(last, (threshold-start)/(end-start));
        return first <= last;
    };
    float first=0.f, last=1.f;
    if (clipAbove(a.y,b.y,g.passageHeight,first,last) && touchesRegion(first,last)) return true;
    if (g.kind == GateKind::RooftopAscent) return false;
    first=0.f; last=1.f;
    const auto& deck = TowerTerraceDeck();
    const float terraceFront = deck.center.z - deck.half.z;
    return clipAbove(a.y,b.y,g.passageHeight-.75f,first,last) &&
           clipAbove(-a.z,-b.z,-terraceFront,first,last) && touchesRegion(first,last);
}
std::vector<Part> Build()
{
    Builder b;
    // Narrow quay sections follow the waterline; the rendered shore and ground use the same box.
    for (int i = -99; i < 99; i++)
    {
        const float z = i * 12.f + 6, edge = limit(z), river = River(z);
        for (float side : {-1.f, 1.f})
        {
            const float inner = std::clamp(river + side * halfChannel, -edge, edge), outer = side * edge,
                        width = (outer - inner) * side;
            if (width <= 0)
                continue;
            b.box((outer + inner) * .5f, -2, z, width * .5f, 2, 6, Material::Ground, world);
            b.box(inner + side * .35f, -1.8f, z, .35f, 1.78f, 6, Material::Stone);
            b.box(inner + side * 4.2f, .032f, z, 3.8f, .03f, 5.99f, Material::Stone);
        }
        if (edge > std::abs(Avenue(z)) + 15)
        {
            float low = z - 6.f, high = z + 6.f;
            if (z < plazaFront)
                high = (std::min)(high, plazaFront - plazaRoadHalf);
            else
                low = (std::max)(low, plazaBack + plazaRoadHalf);
            if (high > low) {
                b.box(Avenue(z), .022f, (low+high)*.5f, 11, .02f, (high-low)*.5f, Material::Road);
                if (z-2.f >= low && z+2.f <= high)
                    b.box(Avenue(z), .055f, z, .13f, .012f, 2, Material::Paint, 0, true);
            }
        }
    }
    b.box(0, WaterSurfaceY - .12f, 0, 4400, .12f, 4400, Material::Sea);
    for (const Bridge* site : bridges)
        b.bridge(*site);
    const float towerX = Avenue(towerZ);
    b.towerSquare(towerX);
    b.building(towerX, towerZ + 12, 23, 26, 151, Material::Glass);
    b.box(towerX, 162.7f, towerZ + 13, 8, 3, 9, Material::Copper, surface);
    b.box(towerX, 172.f, towerZ + 13, .55f, 6.3f, .55f, Material::Paint, surface);
    // The walkable west terrace extends past the tower crown.
    const auto& terrace = TowerTerraceDeck();
    b.parts.push_back(terrace);
    b.plots.push_back({terrace.center.x, terrace.center.z, terrace.half.x, terrace.half.z});
    for (float side : {-1.f, 1.f})
        b.beam({towerX + side * 13, 132, towerZ - 13}, {towerX + side * 13, 148.7f, towerZ - 39}, .85f,
               Material::Steel);
    // Upper rooftops extend past the tower. They supply anchors on the far side of the turn
    // so a runner can gain the last stories over several swings and approach the terrace from its open side.
    b.building(towerX + 94, towerZ - 9, 13, 12, 81, Material::Plaster);
    b.building(towerX + 89, towerZ + 39, 13, 15, 99, Material::Glass);
    b.building(towerX + 73, towerZ + 76, 11, 11, 106, Material::Brick);
    b.building(turnRoofX(), turnRoofZ, turnRoofHalfWidth, turnRoofHalfDepth, turnRoofHeight, Material::Plaster);
    b.building(towerX + 59, towerZ + 115, 15, 16, 131, Material::Plaster);
    b.building(Avenue(towerZ + 130) + 31, towerZ + 130, 15, 18, 145, Material::Glass);
    b.building(towerX - 88, towerZ + 62, 14, 19, 147, Material::Glass);
    b.building(towerX - 82, towerZ - 22, 12, 17, 138, Material::Plaster);
    for (float z = -839; z < 655; z += 54)
        for (float side : {-1.f, 1.f})
        {
            // Gaps in the canal-facing row mark the descending street and the ascending rooftop junction.
            if (side > 0.f && ((z >= -575.f && z <= -450.f) || z >= 580.f))
                continue;
            const int i = int((z + 839) / 54);
            const float h = 83.f + float((i * 17 + (side > 0 ? 12 : 3)) % 42);
            b.building(Avenue(z) + side * (32 + (i % 3) * 4), z, 13, 17, h,
                       i % 4 ? Material::Glass : Material::Plaster);
        }
    for (float z = 260; z < 665; z += 38)
    {
        const int i = int((z - 260) / 38);
        const float side = (i % 2) ? -1.f : 1.f;
        float x = riseX(z) + side * 37;
        if (std::abs(x - Avenue(z)) < 25.f) x = riseX(z) - side * 37;
        b.building(x, z, 11, 13, riseY(z), i % 3 ? Material::Glass : Material::Brick);
    }
    b.box(pillarX(), 29, -538, 3.3f, 29, 3.3f, Material::Copper, anchor);
    b.plots.push_back({pillarX(), -538, 9, 9});
    b.building(relayRoofX(), relayRoofZ, 15, 12, relayRoofHeight, Material::Plaster);
    b.building(waterfrontSquareX - 35, waterfrontStreetZ - 29, 11, 13, 31, Material::Brick);
    b.building(waterfrontSquareX - 12, waterfrontStreetZ + 31, 12, 12, 34, Material::Plaster);
    b.box(waterfrontSquareX, .045f, waterfrontStreetZ, 15, .04f, 16, Material::Stone);
    for (float z : {-233.f, -840.f})
    {
        for (float zoff : {18.f, 64.f})
        {
            float x = River(z) - 55;
            b.building(x - 20, z + zoff, 8, 10, zoff < 30 ? 23.f : 31.f, Material::Plaster);
        }
        b.box(River(z) - 55, .046f, z, 10, .04f, 17, Material::Stone);
    }
    for (int i = 0; i < 54; i++)
    {
        const float z = -1053 + i * 39.f, river = River(z);
        bool approach = false;
        for (const Bridge* site : bridges)
            if (std::abs(z - site->z) < 25)
                approach = true;
        if (approach)
            continue;
        const int j = i % 5;
        b.crane(z, i % 2 ? 1.f : -1.f);
        b.tree(river - halfChannel - 8, z, 9.f + j * .67f);
        b.tree(river - halfChannel - 8, z + 12, 9.7f + j * .33f);
        const float h = 18.f + j * 5.f;
        // Keep the approach and the exit of the turning yard open, including at street level.
        // The little quay sheds and the facades behind the yard supply real anchors on both sides.
        const bool turningYard = z >= -630.f && z <= -510.f;
        const float firstRow = turningYard ? 122.f : 18.f;
        const float secondRow = turningYard ? 157.f : 55.f;
        // Open the mouth of the cross street so the bridge exit can swing onto the quay.
        const float quayRowZ = z == 234.f ? z - 8.f : z == 273.f ? z + 10.f : z;
        b.building(river + halfChannel + firstRow, quayRowZ, 10, 13, h, Material::Brick);
        b.building(river + halfChannel + secondRow, quayRowZ + 6, 16, 14, h + 13, Material::Brick);
        if (turningYard)
            b.building(river + halfChannel + 3.f, z + 8.f, 3.f, 6.f, 8.f, Material::Brick);
        if (std::abs(z + 233) > 50 && std::abs(z + 840) > 50)
            b.building(river - halfChannel - 37, z + 7, 11, 12, 22.f + j * 4.f, Material::Plaster);
    }
    // A local clock tower and the stepped roof line identify the warehouse branch from under the bridge.
    const float clock = bank(-658) + 80;
    b.box(clock, 24, -658, 4.8f, 24, 4.8f, Material::Brick, anchor);
    b.box(clock, 48.8f, -658, 5.4f, .8f, 5.4f, Material::Stone, surface);
    b.parts.push_back({{clock, 52, -658}, {5, 3, 5}, Material::Copper, 0, Shape::Crown});
    b.plots.push_back({clock, -658, 6, 6});
    // Step up from the water-facing roofs towards the cross street and clock tower.
    // Keep the new facades on dry land and leave the approach to the quay gate open.
    b.building(bank(-718) + 39, -718, 8, 5, 23, Material::Plaster);
    b.building(bank(-704) + 86, -704, 9, 12, 37, Material::Brick);
    b.building(bank(-691) + 110, -691, 12, 9, 46, Material::Plaster);
    b.building(bank(-651) + 110, -651, 12, 11, 43, Material::Brick);
    b.building(bank(-637) + 19, -637, 8, 8, 26, Material::Plaster);
    b.building(bank(-630) + 83, -630, 11, 9, 34, Material::Glass);
    // Cross streets, plaza approach, warehouse turn and the tower descent are kept open.
    for (int col = -11; col <= 11; col++)
        for (int row = -18; row <= 18; row++)
        {
            const unsigned s = static_cast<unsigned>((col + 12) * 193 + (row + 18) * 797);
            const float x = col * 59.f + (s % 13), z = row * 59.f + ((s / 7) % 11), hx = 10.f + s % 8,
                        hz = 12.f + (s / 3) % 7;
            if (std::abs(x) + hx + 7 > limit(std::abs(z) + hz) || std::abs(x - River(z)) < 92 + hx ||
                std::abs(x - Avenue(z)) < 23 + hx || (z > 218 && z < 722 && std::abs(x - riseX(z)) < 29 + hx) ||
                (z < -470 && z > -875 && x > Avenue(z) - 28 && x < bank(z) + 148) ||
                (row % 5 == 0 && col % 2 == 0))
                continue;
            float h = 20.f + s % 38;
            if (std::abs(x - Avenue(z)) < 178)
                h += 28 + (s % 30);
            b.building(x, z, hx, hz, h,
                       s % 4 == 0 ? Material::Brick
                       : h > 58   ? Material::Glass
                                  : Material::Plaster);
        }
    // Place supports beside the actual gate-to-gate line, including when a roof
    // is shifted along Z to clear the bridge approach.
    const auto gates = GetCourse(3).gates;
    const auto from = gates[2].center, to = gates[3].center;
    for (int i = 0; i < 8; i++)
    {
        float t = i / 7.f, z = -510 - 317 * t;
        if (std::abs(z - estuary) < estuaryBridge.halfDepth + 16) z = estuary + 30;
        const float streetX = std::lerp(from.x, to.x, (z - from.z) / (to.z - from.z));
        const float side = i % 2 && z > estuary ? 1.f : -1.f;
        b.building(streetX + side * 42.f, z, 10, 13,
                   std::lerp(102.f, 30.f, t), Material::Plaster);
    }
    return std::move(b.parts);
}
std::span<const Part> Layout()
{
    static const auto parts = Build();
    return parts;
}
} // namespace HarborIsland
