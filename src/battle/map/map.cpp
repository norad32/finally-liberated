#include "fl/battle/map.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "io/buildings.hpp"

bool canEntrench(const Map & map, int x, int y)
{
    const Tile * tile = mapTile(map, x, y);
    return !map.city && (tile != nullptr) && (board::terrainKind(tile->terrain) != board::roadTerrain) &&
           (board::terrainKind(tile->terrain) != board::buildingTerrain);
}

const Tile * mapTile(const Map & map, int x, int y)
{
    if (!map.tiles || (x < 0) || (x >= map.width) || (y < -map_limits::rowBias) || (y >= map.height - map_limits::rowBias))
    {
        return nullptr;
    }

    return &map.tiles.at(tileIndex(map, x, y));
}

Tile * mapTile(Map & map, int x, int y)
{
    const Map * readOnly = &map;
    return mapTile(*readOnly, x, y) != nullptr ? &map.tiles.at(tileIndex(map, x, y)) : nullptr;
}

void freeMap(Map & map)
{
    map = Map{};
}
