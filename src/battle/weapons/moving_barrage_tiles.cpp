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
    const Tile * tile = mapTile(map, position.x, position.y);
    return (tile != nullptr) && (board::terrainKind(tile->terrain) == board::barrageTerrain);
}

/* Overlapping fields keep the earlier snapshot for any tile already marked. Store just the
   two affected terrain components. */
void weapon::snapshot(Map & map, Position position, MovingBarrageSnapshot & saved, bool save)
{
    for (int i = 0; std::cmp_less(i, game_limits::movingBarrageTiles); i++)
    {
        const int x = position.x + (i % 5) - (i / 5);
        const int y = position.y - 2 + (((i / 5) + (i % 5) + static_cast<int>(binary::parity(position.x) == 0)) / 2);
        Tile * tile = mapTile(map, x, y);

        if (tile == nullptr)
        {
            continue;
        }

        if (save && (board::terrainKind(tile->terrain) != board::barrageTerrain))
        {
            saved.terrain.at(i) = board::terrainKind(tile->terrain);
            saved.height.at(i) = tile->feature >> 4U;
        }

        if (!save && (saved.terrain.at(i) != board::barrageTerrain))
        {
            tile->terrain = (tile->terrain & ~board::terrainMask) | saved.terrain.at(i);
            tile->feature = (tile->feature & featureMask) | (static_cast<unsigned>(saved.height.at(i)) << 4U);
        }
    }
}

void weapon::markMovingBarrage(Map & map, Position position)
{
    Tile * tile = mapTile(map, position.x, position.y);

    if (tile != nullptr)
    {
        tile->terrain |= board::terrainMask;
    }

    for (int d = 0; d < board::directions; d++)
    {
        const Position tilePosition = board::adjacent(position, d);
        tile = mapTile(map, tilePosition.x, tilePosition.y);

        if (tile == nullptr)
        {
            continue;
        }

        tile->terrain |= board::terrainMask;
        tile->feature = (tile->feature & featureMask) | fieldHeight;
    }
}
