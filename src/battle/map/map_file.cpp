#include "battle/map/footprints.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/text.hpp"
#include "io/buildings.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace
{

constexpr int tagBytes = 40;
constexpr int tilesPerSet = 128;
constexpr int tileBytes = 2051;
constexpr unsigned redGreen = 0x7fe0U;
constexpr unsigned blue = 31U;
constexpr int areaBytes = 35;
constexpr int unusedAreaBytes = 11;
constexpr int lastTerrain = board::barrageTerrain;
constexpr int bottomMargin = 9;
constexpr unsigned edgeTerrain = board::impassableTerrain;
constexpr int mapExtent = 128;
constexpr unsigned headerBytes = 176U;
constexpr int tilePathBytes = 20;
constexpr int signatureLength = 26;
constexpr int version = 50;

bool readTiles(Reader reader, TileSet * set, int tileSetIndex)
{
    static constexpr auto signature = std::to_array("Tileset (C) 1996 HDI Ver 3.00\x1a");
    const uint8_t * tag = take(&reader, sizeof signature - 1);

    if ((tag == nullptr) || (memcmp(tag, signature.data(), sizeof signature - 1) != 0))
    {
        return false;
    }

    set->count = binary::signedDword(&reader);
    set->kind = binary::signedDword(&reader);

    if ((set->count < 1) || (set->count > tilesPerSet) || ((tileSetIndex != 0) && (set->kind == 2)) ||
        (reader.left < static_cast<size_t>(set->count) * tileBytes))
    {
        return false;
    }

    set->pixels.allocate(static_cast<size_t>(set->count) * board::tileArea);
    set->colours.allocate(set->count);
    set->terrain.allocate(set->count);

    if (!set->pixels || !set->terrain || !set->colours)
    {
        return false;
    }

    for (int i = 0; i < set->count * board::tileArea; i++)
    {
        const uint16_t v = word(&reader);
        set->pixels.at(i) = static_cast<uint16_t>(((unsigned{v} & redGreen) << 1U) | (unsigned{v} & blue));
    }

    for (int i = 0; i < set->count; i++)
    {
        set->colours.at(i) = word(&reader);
    }

    for (int i = 0; i < set->count; i++)
    {
        set->terrain.at(i) = byte(&reader);
    }

    return !reader.failed;
}

bool readAreas(Reader * reader, Map & map)
{
    map.areas = word(reader);

    if (static_cast<size_t>(map.areas) > reader->left / areaBytes)
    {
        return false;
    }

    map.decorations.allocate(map.areas);

    if ((map.areas != 0) && !map.decorations)
    {
        return false;
    }

    for (int i = 0; i < map.areas; i++)
    {
        Area * area = &map.decorations.at(i);
        area->x = byte(reader);
        area->y = byte(reader);
        area->dx = byte(reader);
        area->dy = byte(reader);
        area->image = dword(reader);

        for (int j = 0; j < 3; j++)
        {
            area->actions.at(j) = dword(reader);
        }

        area->terrain = dword(reader);
        take(reader, unusedAreaBytes);

        /* Decorations follow building footprints. UINT32_MAX preserves the previous movement cost. */
        if (area->terrain != UINT32_MAX)
        {
            Tile * tile = mapTile(map, area->x, area->y);

            if ((area->terrain > lastTerrain) || (tile == nullptr))
            {
                return false;
            }

            tile->terrain = (tile->terrain & ~board::terrainMask) | area->terrain;
        }
    }

    return !reader->failed;
}

void markEdges(Map & map)
{
    for (int x = 0; x < map.width; x++)
    {
        const auto column = map.tiles.view().subspan(static_cast<size_t>(x) * map.height, map.height);

        for (int edge = 0; edge < 2; edge++)
        {
            for (int i = 0; i < map.height; i++)
            {
                const int j = (edge != 0) ? map.height - 1 - i : i;
                Tile & tile = storage::at(column, j);
                const int py = ((j - map_limits::rowBias) * 32) - (binary::parity(x) * 16) -
                               binary::masked(tile.flags, board::elevationMask);

                if ((edge != 0) ? py <= (map.height - bottomMargin) * board::tilePixels : py >= 0)
                {
                    break;
                }

                tile.terrain = (tile.terrain & ~board::terrainMask) | edgeTerrain;
                tile.feature = board::heightMask;
            }
        }

        if ((x == 0) || (x == map.width - 1))
        {
            for (int j = 0; j < map.height; j++)
            {
                auto & tile = storage::at(column, j);
                tile.terrain = (tile.terrain & ~board::terrainMask) | edgeTerrain;
                tile.feature = board::heightMask;
            }
        }
    }
}

bool readMapGrid(Reader & reader, Map & map, const char * root)
{
    const uint32_t size = dword(&reader);
    map.width = word(&reader);
    map.height = word(&reader);

    if ((map.width < 2) || (map.width > mapExtent) || (map.height <= 2 * map_limits::rowBias) || (map.height > mapExtent) ||
        (size != headerBytes + (static_cast<unsigned>(map.width) * map.height)))
    {
        return false;
    }

    for (int i = 0; i < map_limits::mapSlots; i++)
    {
        const auto field = reader.read(map_limits::buildingNameBytes);

        if (!field || (memchr(field->data(), 0, field->size()) == nullptr))
        {
            return false;
        }

        const auto label = text::field<map_limits::buildingNameBytes>(*field);
        const char * name = label.data();

        if (i == 0)
        {
            map.city = (strncmp(name, "CITY", 4) == 0);
        }

        if (strcmp(name, "!empty!") == 0)
        {
            continue;
        }

        std::array<char, tilePathBytes> path{};
        text::write(path, "til/%s.til", name);
        Asset asset;

        if (!readAsset(root, path.data(), &asset))
        {
            return false;
        }

        const bool ok = readTiles(Reader{.p = asset.bytes, .left = asset.size, .failed = false}, &map.sets.at(i), i);
        asset = {};

        if (!ok)
        {
            return false;
        }
    }

    map.tiles.allocate(static_cast<size_t>(map.width) * map.height);

    if (!map.tiles)
    {
        return false;
    }

    for (int y = 0; y < map.height + 2; y++)
    {
        map.edge.at(y).flags = board::firstFlatTile;
    }

    for (int x = 0; x < map.width; x++)
    {
        for (int y = -map_limits::rowBias; y < map.height - map_limits::rowBias; y++)
        {
            Tile & tile = map.tiles.at(tileIndex(map, x, y));
            tile.flags = word(&reader);
            const int tileSetIndex = binary::masked(tile.flags, board::setMask);
            const int code = binary::masked((tile.flags >> 7U), 127U);

            if ((tileSetIndex >= map_limits::mapSlots) || (code >= map.sets.at(tileSetIndex).count))
            {
                return false;
            }

            tile.terrain = map.sets.at(tileSetIndex).terrain.at(code);
        }
    }

    if (reader.failed || !building_io::read(reader, map) || !readBuildings(root, map) || !readAreas(&reader, map))
    {
        return false;
    }

    markEdges(map);
    return true;
}

bool mapBody(Reader reader, Map & map, const char * root)
{
    const uint8_t * tag = take(&reader, tagBytes);

    if ((tag == nullptr) || (memcmp(tag, "Copyright H.D.I., Version ", signatureLength) != 0) || (word(&reader) != version))
    {
        return false;
    }

    return readMapGrid(reader, map, root);
}

} // namespace

bool loadMap(const char * root, const char * name, Map & map)
{
    std::array<char, record_size::mapPathBytes + sizeof("mpp/") - 1> path{};
    Asset asset;

    if ((snprintf(path.data(), sizeof path, "mpp/%s", name) >= static_cast<int>(sizeof path)) ||
        !readAsset(root, path.data(), &asset))
    {
        return false;
    }

    Map m = {};

    if (!mapBody(Reader{.p = asset.bytes, .left = asset.size, .failed = false}, m, root))
    {
        return false;
    }

    map = std::move(m);
    return true;
}
