#pragma once
#include "../../Engine/Physics/PhysicsWorld.h"
#include <span>
#include <vector>

namespace HarborIsland
{
using DirectX::XMFLOAT3;
inline constexpr float WaterSurfaceY = -3.38f;
struct Bridge
{
    float z, deckY, halfDepth;
    bool suspension;
    static constexpr float deckHalfHeight = 1.05f;
    static constexpr float pierOffset = 39.f, pierHalfDepth = 1.3f;
};
enum class Material
{
    Sea,
    Ground,
    Road,
    Stone,
    Brick,
    Glass,
    Plaster,
    Copper,
    Steel,
    Slate,
    Bark,
    Leaf,
    Light,
    Paint,
    WestGlass
};
enum class Shape
{
    Box,
    Crown,
    Beam
};
struct Part
{
    XMFLOAT3 center, half;
    Material material;
    CollisionMask layers;
    Shape shape = Shape::Box;
    bool detail = false;
    XMFLOAT3 beamDirection{};
    bool bridgeDeck = false;
};
enum class GateKind
{
    Region,
    UnderBridge,
    Terrace,
    RooftopAscent,
    AirArc
};
struct Gate
{
    XMFLOAT3 center;
    float radius;
    const char *name;
    GateKind kind = GateKind::Region;
    float passageHeight = 0;
    const Bridge *bridge = nullptr;
    float heading = 0.f; // Air gate normal, radians from +Z.
    bool pairedPierLights = false;
    float AirHalfHeight() const { return radius * .65f; }
};
struct Course
{
    XMFLOAT3 start;
    float heading;
    std::span<const Gate> gates;
};

// World metres. Z increases eastward along the canal, X towards the warehouse bank.
float River(float z);
float Avenue(float z);
XMFLOAT3 RooftopAscentPoint(float progress);
Part RooftopAscentDeck();
const Part& TowerTerraceDeck();
bool NearBridge(const XMFLOAT3 &position);
void EaseCanalSwingDescent(const XMFLOAT3& feet, XMFLOAT3& velocity);
void EaseEastBridgeDescent(const XMFLOAT3& feet, XMFLOAT3& velocity, float dt);
Course GetCourse(int stage);
bool Crosses(const Gate &gate, const XMFLOAT3 &from, const XMFLOAT3 &to);
std::vector<Part> Build();
std::span<const Part> Layout();
} // namespace HarborIsland
