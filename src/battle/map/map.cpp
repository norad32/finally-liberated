#include "fl/battle/map.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "io/structures.hpp"

bool canEntrench(const Map & map, int x, int y)
{
    const Cell * cell = mapCell(map, x, y);
    return !map.city && (cell != nullptr) && (board::terrainKind(cell->terrain) != 2) &&
           (board::terrainKind(cell->terrain) != board::buildingTerrain);
}

const Cell * mapCell(const Map & map, int x, int y)
{
    if (!map.cells || (x < 0) || (x >= map.width) || (y < -map_limits::rowBias) || (y >= map.height - map_limits::rowBias))
    {
        return nullptr;
    }

    return &map.cells.at(cellIndex(map, x, y));
}

Cell * mapCell(Map & map, int x, int y)
{
    const Map * readOnly = &map;
    return mapCell(*readOnly, x, y) != nullptr ? &map.cells.at(cellIndex(map, x, y)) : nullptr;
}

void freeMap(Map & map)
{
    map = Map{};
}
