#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include <algorithm>
#include <array>

Position armyEdge(const Battlefield & battlefield, int armyIndex)
{
    static const std::array<Position, 4> anchor = {
        {
            {.x = 35, .y = 68, .facing = 0},
            {.x = 1, .y = 35, .facing = 0},
            {.x = 35, .y = 1, .facing = 0},
            {.x = 68, .y = 35, .facing = 0},
        },
    };
    return anchor.at(deploymentFacing(battlefield.scenario, static_cast<int>(defends(battlefield, armyIndex))) / 2);
}

namespace
{

constexpr int exitHeight = 15;
constexpr int boundary = 68;
constexpr int northLimit = 5;
constexpr int lastRow = 73;

} // namespace

bool isExitTile(const Tile * tile)
{
    return (tile != nullptr) && ((tile->feature >> 4U) == exitHeight) &&
           (board::terrainKind(tile->terrain) == board::impassableTerrain);
}

Position boundaryTile(const Battlefield & battlefield, Position goal)
{
    goal.x = std::max(goal.x, 1);

    goal.x = std::min(goal.x, boundary);

    if (goal.y <= 1)
    {
        while ((goal.y < northLimit) && isExitTile(mapTile(battlefield.map, goal.x, goal.y)))
        {
            goal.y++;
        }
    }
    else if (goal.y >= boundary)
    {
        while (const Tile * tile = mapTile(battlefield.map, goal.x, goal.y))
        {
            if (isExitTile(tile) || ((goal.y >= lastRow) && (board::terrainKind(tile->terrain) == board::impassableTerrain)))
            {
                break;
            }

            goal.y++;
        }

        goal.y--;
    }

    return goal;
}
