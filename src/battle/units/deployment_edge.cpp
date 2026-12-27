#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include <algorithm>
#include <array>

Position armyEdge(const Battlefield & battlefield, int side)
{
    static const std::array<Position, 4> anchor = {
        {
            {.x = 35, .y = 68, .facing = 0},
            {.x = 1, .y = 35, .facing = 0},
            {.x = 35, .y = 1, .facing = 0},
            {.x = 68, .y = 35, .facing = 0},
        },
    };
    return anchor.at(deploymentFacing(battlefield.scenario, static_cast<int>(defends(battlefield, side))) / 2);
}

namespace
{

constexpr int exitHeight = 15;
constexpr int boundary = 68;
constexpr int northLimit = 5;
constexpr int lastRow = 73;

} // namespace

bool isExitTile(const Cell * cell)
{
    return (cell != nullptr) && ((cell->feature >> 4U) == exitHeight) &&
           (board::terrainKind(cell->terrain) == board::blockedTerrain);
}

/* Scan past the north boundary or up to the south one. */
Position boundaryCell(const Battlefield & battlefield, Position goal)
{
    goal.x = std::max(goal.x, 1);

    goal.x = std::min(goal.x, boundary);

    if (goal.y <= 1)
    {
        while ((goal.y < northLimit) && isExitTile(mapCell(battlefield.map, goal.x, goal.y)))
        {
            goal.y++;
        }
    }
    else if (goal.y >= boundary)
    {
        while (const Cell * cell = mapCell(battlefield.map, goal.x, goal.y))
        {
            if (isExitTile(cell) || ((goal.y >= lastRow) && (board::terrainKind(cell->terrain) == board::blockedTerrain)))
            {
                break;
            }

            goal.y++;
        }

        goal.y--;
    }

    return goal;
}
