#pragma once
#include "PortIsland.h"

// Binary order in the West, Districts and Vessels packs.
// A placement always uses the near ID. The renderer selects the distance variant.
namespace CityModel
{
enum Id : unsigned
{
    Terrace, Crown, Ribbon, Court, FarTerrace, FarCrown, FarRibbon, FarCourt,
    Boulevard, Alley, Street, Avenue, BoulevardStreet, BoulevardAlley, BoulevardAvenue, AlleyStreet,
    Zelkova, Linden, ColumnTree, ArmLight, Lantern, MainSignal, SideSignal, Walk, Wait,
    CentralTower, Canyon, FarTower, FarCanyon,
    OldTown, Warehouse, Bay, Midrise, FarOldTown, FarWarehouse, FarBay, FarMidrise,
    Bridge1, Bridge2, Bridge3, Bridge4, Bridge5, Bridge6,
    Clock, Beacon, Observatory, Wheel, Stadium, Crane, Elm,
    CanalPier, BracedArm, LightHead, RiverPier, RiverLookout, RailDeck, RailPier,
    QuayEdge, FestivalLamp, GardenSeat, Footpath,
    Compass, Pavilion, PlazaMarket, Cafe, Produce, Shelter, PocketTree, RoofPlant,
    Lattice, Solarium, Tide, TwinTower, SkyGallery,
    FarLattice, FarSolarium, FarTide, FarTwinTower, FarSkyGallery,
    Apron, CitySign, Coffee, Outfitter, Books, Totem, Sedan, Compact, Van, Bus, BusStop,
    OldWalk, DockWalk, BayWalk, Baker, Florist, QuayKiosk, Surf, Garage, Metro, Landscape,
    LakeHouse, Willow, Reeds, Fountain, Arbor, Banner, Sloop, FingerPier, Shade,
    CargoShip, CraneShip, Ferry, FanBase, FanRotor,
    Count
};
static_assert(FarSkyGallery - FarLattice == SkyGallery - Lattice);
}

struct PortPlacement
{
    unsigned model;
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 scale;
    float yaw;
    // Align the two ends of a quay with the surveyed bank, in local Z per metre of X.
    float shear = 0;
    // Signed metres per second along local -Z, for the wake of a moving vessel.
    float speed = 0;
    // The owning vessel flashes as the player enters its updraft.
    float updraftPulse = 0;
};

namespace PortStreet
{
// The material codes are used only on the port renderer's procedural ground pass.
enum class District : unsigned { City = 16, OldTown, Docks, Bay };
District Style(float east, float south);
bool IsGridSurface(const HarborIsland::Part& part);

struct Panel
{
    float axis, start, end, halfWidth;
    bool eastWest, junction;
    District style;
    // Distances from the first/last edge to the nearest junction, in metres.
    float atStart, atEnd;
};
}

namespace Waterfront
{
struct Section
{
    // The adjoining strips share both the sea wall and the inland edge.
    struct End { DirectX::XMFLOAT3 rim, inland; float station; };
    End a,b;
    bool landing;
};
}

struct PortCityLayout
{
    std::vector<PortPlacement> objects;
    // A replaced part keeps its original collider and wire anchor.
    std::vector<bool> replaced;
    std::vector<HarborIsland::Part> pavement;
    std::vector<PortStreet::Panel> streets;
    std::vector<Waterfront::Section> coast;

    static PortCityLayout Build(const PortIsland::Plan& plan);

private:
    void AppendWestStreets(const PortIsland::Plan& plan);
    void AppendDistrictStreets(const PortIsland::Plan& plan);
    void AppendPublicSpaces(const PortIsland::Plan& plan);
    void AppendWaterfront();
};
