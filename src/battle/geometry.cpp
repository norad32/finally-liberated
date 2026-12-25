#include "fl/battle.hpp"
#include "fl/io/reader.hpp"

namespace
{

bool isSlope(const Cell & cell)
{
    const int tile = cell.flags >> 7U;
    return (tile != 0) && (tile < board::firstFlatTile);
}

} // namespace

int groundY(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    int y = (position.y * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::halfTile : 0) -
            binary::masked(cell->flags, board::elevationMask);

    if (isSlope(*cell) && (map->sets.at(binary::masked(cell->flags, board::setMask)).kind != 0))
    {
        y -= board::quarterTile;
    }

    return y;
}

int screenY(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (position.y * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::elevationStep : 0) -
           binary::masked(cell->flags, board::elevationMask) - (isSlope(*cell) ? board::quarterTile : 0);
}
