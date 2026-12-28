#include "fl/battle/structures.hpp"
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
        const Cell * cell = mapCell(map, position.x, position.y);

        if (cell == nullptr)
        {
            break;
        }

        if (!cell->road && ((cell->feature >> 4U) >= h))
        {
            return true;
        }
    }

    return false;
}

bool markStructure(Battlefield & battlefield, Structure * structure, int fromX, int toX, bool all)
{
    const Map & map = battlefield.map;
    Reader reader = structure->footprint;
    bool relevant = all;
    bool occupied = map.markAllStructures;

    while (reader.left != 0U)
    {
        const FootprintTile tile = nextFootprintTile(*structure, reader);
        const int x = tile.x;
        int y = tile.y;
        int rows = tile.height / 2;

        if ((x == fromX) || (x == toX))
        {
            relevant = true;
        }

        for (; !occupied && (rows > 0) && (y >= 0); rows--, y--)
        {
            if (mapCell(map, x, y) == nullptr)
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

    const bool changed = (binary::masked(structure->flags, occupiedFlag) != 0) != occupied;
    structure->flags = occupied ? occupiedBit : structure->flags & ~occupiedFlag;
    return changed;
}

/* On entry, scan every building. During a move, scan only the endpoint columns but still
   check each building's whole footprint. */
bool markStructures(Battlefield & battlefield, int fromX, int toX, bool all)
{
    Map & map = battlefield.map;
    bool changed = false;

    for (int i = 0; i < map.structures; i++)
    {
        changed |= markStructure(battlefield, &map.objects.at(i), fromX, toX, all);
    }

    return changed;
}

} // namespace

bool checkStructures(Battlefield & battlefield)
{
    return markStructures(battlefield, 0, 0, true);
}

void refreshStructures(Battlefield & battlefield, Position from, Position position)
{
    if ((obstructed(battlefield.map, from) || obstructed(battlefield.map, position)) &&
        markStructures(battlefield, from.x, position.x, false))
    {
        battlefield.map.stale = true;
    }
}
