#include "battle/weapons/moving_barrage_tiles.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <utility>

namespace
{

constexpr unsigned featureMask = 15U;
constexpr unsigned fieldHeight = 0x20U;

} // namespace

bool weapon::inMovingBarrage(const Map & map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (board::terrainKind(cell->terrain) == board::fieldTerrain);
}

/* Overlapping fields keep the earlier snapshot for any cell already marked. Store just the
   two affected terrain components. */
void weapon::snapshot(Map & map, Position position, MovingBarrageSnapshot & saved, bool save)
{
    for (int i = 0; std::cmp_less(i, game_limits::movingBarrageCells); i++)
    {
        const int x = position.x + (i % 5) - (i / 5);
        const int y = position.y - 2 + (((i / 5) + (i % 5) + static_cast<int>(binary::parity(position.x) == 0)) / 2);
        Cell * cell = mapCell(map, x, y);

        if (cell == nullptr)
        {
            continue;
        }

        if (save && (board::terrainKind(cell->terrain) != board::fieldTerrain))
        {
            saved.terrain.at(i) = board::terrainKind(cell->terrain);
            saved.height.at(i) = cell->feature >> 4U;
        }

        if (!save && (saved.terrain.at(i) != board::fieldTerrain))
        {
            cell->terrain = (cell->terrain & ~board::terrainMask) | saved.terrain.at(i);
            cell->feature = (cell->feature & featureMask) | (static_cast<unsigned>(saved.height.at(i)) << 4U);
        }
    }
}

void weapon::markMovingBarrage(Map & map, Position position)
{
    Cell * cell = mapCell(map, position.x, position.y);

    if (cell != nullptr)
    {
        cell->terrain |= board::terrainMask;
    }

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(position, d);
        cell = mapCell(map, tile.x, tile.y);

        if (cell == nullptr)
        {
            continue;
        }

        cell->terrain |= board::terrainMask;
        cell->feature = (cell->feature & featureMask) | fieldHeight;
    }
}
