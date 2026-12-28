#include "fl/battle/buildings.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/map/footprints.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"

namespace
{

constexpr int heightLimit = 15;
constexpr unsigned armyMask = 0xf000000U;
constexpr unsigned occupiedFlag = 8U;
constexpr int occupiedBit = 8;

bool obstructed(const Map & map, Position position)
{
    for (int h = 1; h <= heightLimit; h += 2, position.y++)
    {
        const Tile * tile = mapTile(map, position.x, position.y);

        if (tile == nullptr)
        {
            break;
        }

        if (!tile->road && ((tile->feature >> 4U) >= h))
        {
            return true;
        }
    }

    return false;
}

bool markBuilding(Battlefield & battlefield, Building * building, int fromX, int toX, bool all)
{
    const Map & map = battlefield.map;
    Reader reader = building->footprint;
    bool relevant = all;
    bool occupied = map.markAllBuildings;

    while (reader.left != 0U)
    {
        const FootprintTile tile = nextFootprintTile(*building, reader);
        const int x = tile.x;
        int y = tile.y;
        int rows = tile.height / 2;

        if ((x == fromX) || (x == toX))
        {
            relevant = true;
        }

        for (; !occupied && (rows > 0) && (y >= 0); rows--, y--)
        {
            if (mapTile(map, x, y) == nullptr)
            {
                continue;
            }

            for (int j = 0; j < battlefield.count; j++)
            {
                const unsigned tags = occupancyAt(battlefield.units.at(j), x, y, false, battlefield.viewer);

                if (((tags & armyMask) != 0U) && ((tags & occupancy_rules::hiddenTag) == 0U))
                {
                    occupied = true;
                    break;
                }
            }
        }
    }

    if (!relevant)
    {
        return false;
    }

    const bool changed = (binary::masked(building->flags, occupiedFlag) != 0) != occupied;
    building->flags = occupied ? occupiedBit : building->flags & ~occupiedFlag;
    return changed;
}

/* On entry, scan every building. During a move, scan only the endpoint columns but still
   check each building's whole footprint. */
bool markBuildings(Battlefield & battlefield, int fromX, int toX, bool all)
{
    Map & map = battlefield.map;
    bool changed = false;

    for (int i = 0; i < map.buildings; i++)
    {
        changed |= markBuilding(battlefield, &map.objects.at(i), fromX, toX, all);
    }

    return changed;
}

} // namespace

bool checkBuildings(Battlefield & battlefield)
{
    return markBuildings(battlefield, 0, 0, true);
}

void refreshBuildings(Battlefield & battlefield, Position from, Position position)
{
    if ((obstructed(battlefield.map, from) || obstructed(battlefield.map, position)) &&
        markBuildings(battlefield, from.x, position.x, false))
    {
        battlefield.map.stale = true;
    }
}
