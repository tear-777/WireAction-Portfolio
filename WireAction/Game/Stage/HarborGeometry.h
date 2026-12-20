#pragma once
#include "CityGeometry.h"
#include "HarborIsland.h"
namespace PortStreet { struct Panel; }
namespace Waterfront { struct Section; }

namespace HarborIsland
{
void AppendGeometry(CityGeometry::Geometry &mesh, const Part &part);
void AppendPortRoad(CityGeometry::Geometry &mesh, const Part &road);
void AppendStreetPanel(CityGeometry::Geometry &mesh, const PortStreet::Panel& road);
void AppendBridgeStep(CityGeometry::Geometry &mesh, const Part &step);
void AppendSeawall(CityGeometry::Geometry& surface, CityGeometry::Geometry& detail,
                   const Waterfront::Section& section);
}
