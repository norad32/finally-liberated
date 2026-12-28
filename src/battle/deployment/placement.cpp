#include "battle/deployment/placement.hpp"
#include "battle/board/travel_cost.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/reader.hpp"

namespace
{

constexpr int clearance = 32;

} // namespace

/* A zero-length move still checks live occupancy. */
bool canDeployAt(const Battlefield & battlefield, const Unit & unit, int x, int y)
{
    return battlefield.deploymentAreas.contains(x, y) && (placementCost(battlefield, unit, x, y, true) < route_flag::blocked);
}

/* Flyers start three levels up. Only obstructions above their current altitude raise
   them again. */
void placeFlyer(const Battlefield & battlefield, Unit & unit)
{
    if (!unit.isFlyer())
    {
        return;
    }

    const Cell * cell = mapCell(battlefield.map, unit.position.x, unit.position.y);
    const int floor = binary::masked(cell->feature, board::heightMask);

    if (floor > unit.altitude)
    {
        unit.flightFloor = floor;
        unit.altitude = floor + clearance;
    }
}
