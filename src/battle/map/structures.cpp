#include "fl/battle/structures.hpp"
#include "battle/map/structures.hpp"
#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/battle/footprint.hpp"
#include "fl/battle/match.hpp"
#include "fl/data.hpp"

namespace structure_rules
{

constexpr int heightLimit = 15;
constexpr unsigned sideMask = 0xf000000U;
constexpr unsigned occupiedFlag = 8U;
constexpr int occupiedBit = 8;

} // namespace structure_rules

namespace
{

bool obstructed(const Map * map, Position position)
{
    for (int h = 1; h <= structure_rules::heightLimit; h += 2, position.y++)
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

bool markStructure(MatchState * session, Structure * structure, int fromX, int toX, bool all)
{
    const Map * map = &session->map;
    Reader reader = structure->footprint;
    bool relevant = all;
    bool occupied = map->markAllStructures;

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

            for (int j = 0; j < session->count; j++)
            {
                const unsigned tags = occupancyAt(&session->units.at(j), x, y, false, session->owner);

                if (((tags & structure_rules::sideMask) != 0U) && ((tags & occupancy_rules::hiddenTag) == 0U))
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

    const bool changed = (binary::masked(structure->flags, structure_rules::occupiedFlag) != 0) != occupied;
    structure->flags = occupied ? structure_rules::occupiedBit : structure->flags & ~structure_rules::occupiedFlag;
    return changed;
}

/* On entry, scan every building. During a move, scan only the endpoint columns but still
   check each building's whole footprint. */
bool markStructures(MatchState * session, int fromX, int toX, bool all)
{
    Map * map = &session->map;
    bool changed = false;

    for (int i = 0; i < map->structures; i++)
    {
        changed |= markStructure(session, &map->objects.at(i), fromX, toX, all);
    }

    return changed;
}

} // namespace

bool checkStructures(MatchState * session)
{
    return markStructures(session, 0, 0, true);
}

void refreshStructures(MatchState * session, Position from, Position position)
{
    if ((obstructed(&session->map, from) || obstructed(&session->map, position)) &&
        markStructures(session, from.x, position.x, false))
    {
        session->map.stale = true;
    }
}
