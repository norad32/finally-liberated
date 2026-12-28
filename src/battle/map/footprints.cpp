#include "battle/map/footprints.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/buffer.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/platform/files.hpp"
#include "fl/text.hpp"
#include "io/buildings.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace
{

constexpr int tagBytes = 40;
constexpr int keyBytes = 13;
constexpr unsigned crossing = 8U;
constexpr unsigned featureMask = 15U;
constexpr unsigned crossingMask = 0xfffU;
constexpr int craterStage = 6;

/* BDG v3. The part array precedes the staggered footprint. */
bool footprint(Building * building, File archive)
{
    std::array<char, keyBytes> key{};
    text::write(key, "%.8s.bdg", building->name.data());
    Reader reader = archiveMember(archive, key.data());
    const uint8_t * tag = take(&reader, tagBytes);

    if ((tag == nullptr) || (memcmp(tag, "(C) 1996 H.D.I. Version 3.00 Structures\x1a", tagBytes) != 0))
    {
        return false;
    }

    building->width = word(&reader);
    building->height = word(&reader);
    const int parts = word(&reader);
    constexpr size_t partBytes = 12;
    const uint8_t * data = take(&reader, partBytes * parts);
    building->parts = Reader{.p = data, .left = partBytes * parts, .failed = false};
    const int count = word(&reader);
    building->originX = static_cast<int16_t>(word(&reader));
    building->originY = static_cast<int16_t>(word(&reader));

    if (reader.failed || (reader.left != 2 * sizeof(uint32_t) * count))
    {
        return false;
    }

    building->footprint = reader;
    return true;
}

/* Removal writes a negative height into the upper twelve bits; replacing the height later
   clears only the low four. */
enum class FootprintMode : int8_t
{
    Remove = -1,
    Mark = 0,
    Install = 1,
};

void apply(Map & map, Building * building, FootprintMode mode)
{
    Reader reader = building->footprint;

    if (mode == FootprintMode::Mark)
    {
        building->flags &= ~crossing;
    }

    while (reader.left != 0U)
    {
        const auto [x, y, height, crossings] = nextFootprintTile(*building, reader);

        if ((mode == FootprintMode::Mark) && (height / 2 == 0))
        {
            break;
        }

        Tile * tile = mapTile(map, x, y);

        if ((tile == nullptr) && (mode != FootprintMode::Mark) && ((x < 0) || (x >= map.width)) && (x >= -2) &&
            (x <= map.width + 1) && (y >= 0) && (y < map.height + 2))
        {
            tile = &map.edge.at(y);
        }

        if (tile == nullptr)
        {
            continue;
        }

        if (mode == FootprintMode::Mark)
        {
            if (tile->outside)
            {
                continue;
            }

            building->flags = crossing;
            break;
        }

        /* The sentinel rejects tile changes, but its extra word still receives the crossing mask
           and movement cost. */
        if (tile->flags != board::firstFlatTile)
        {
            const unsigned bits = static_cast<unsigned>(height * std::to_underlying(mode));
            tile->feature = (bits & featureMask) << 4U;
            tile->highFlags |= bits >> 4U;
            tile->road = binary::masked(building->flags, 4U) != 0;
        }

        constexpr unsigned crossingFlag = 0x8000U;
        tile->crossings = static_cast<uint16_t>(static_cast<unsigned>(crossings) | crossingFlag);
        tile->terrain = (tile->terrain & ~board::terrainMask) |
                        ((binary::masked(crossings, crossingMask) != 0) ? building->cost : board::impassableTerrain);
    }
}

} // namespace

void markObjects(Map & map)
{
    for (int i = 0; i < map.buildings; i++)
    {
        apply(map, &map.objects.at(i), FootprintMode::Mark);
    }
}

namespace
{

Building * buildingAt(Map & map, int x, int y, bool damageable)
{
    for (int i = map.buildings - 1; i >= 0; i--)
    {
        Building * building = &map.objects.at(i);

        if (damageable && (building->damage == 0U))
        {
            continue;
        }

        Reader tiles = building->footprint;

        while (tiles.left != 0U)
        {
            const FootprintTile tilePosition = nextFootprintTile(*building, tiles);

            if ((tilePosition.x == x) && (tilePosition.y == y))
            {
                return building;
            }
        }
    }

    return nullptr;
}

} // namespace

bool isCrater(const Building & building)
{
    return std::string_view{building.name.data(), building.name.size()}.substr(1).starts_with("_HOLE");
}

Building * findBuilding(Map & map, int x, int y)
{
    return buildingAt(map, x, y, false);
}

Building * findDamageable(Map & map, int x, int y)
{
    return buildingAt(map, x, y, true);
}

bool damageObject(Map & map, Building * building)
{
    Building ruin = *building;
    const size_t n = strlen(ruin.name.data());

    if ((n == 0U) || (ruin.name.at(n - 1) != '0'))
    {
        return false;
    }

    ruin.name.at(n - 1) = '1';
    ruin.cost = building->ruinCost;
    ruin.damage = 0;

    if (!footprint(&ruin, map.buildingArchive.asFile()))
    {
        return false;
    }

    apply(map, building, FootprintMode::Remove);
    /* The ruin can be smaller. Recalculate the movement cost of each original tile first. */
    Reader reader = building->footprint;

    while (reader.left != 0U)
    {
        const FootprintTile tilePosition = nextFootprintTile(*building, reader);
        Tile * tile = mapTile(map, tilePosition.x, tilePosition.y);

        if (tile != nullptr)
        {
            tile->terrain = (tile->terrain & ~board::terrainMask) | ruin.cost;
        }
    }

    *building = ruin;
    apply(map, building, FootprintMode::Install);
    return true;
}

/* A fresh hole is scenery only. The cost and crossing mask change when the second blast
   exhausts its initial resistance. */
bool updateCrater(Map & map, int x, int y, Building * building, char theme)
{
    if (building == nullptr)
    {
        if ((map.buildings >= UINT16_MAX) || (mapTile(map, x, y) == nullptr))
        {
            return false;
        }

        Building newHole = {
            .name = {"A_HOLE1"},
            .x = static_cast<int16_t>(x),
            .y = static_cast<int16_t>(y),
            .ruinCost = 1,
            .collapseSet = UINT32_MAX,
            .collapseAction = UINT32_MAX,
            .resistance = 2,
        };
        newHole.name.front() = theme;

        if (!footprint(&newHole, map.buildingArchive.asFile()))
        {
            return false;
        }

        storage::Buffer<Building> list{static_cast<size_t>(map.buildings) + 1};

        if (!list)
        {
            return false;
        }

        std::copy_n(map.objects.data(), map.buildings, list.data());
        list.at(map.buildings++) = newHole;
        map.objects = std::move(list);
        return true;
    }

    if (!isCrater(*building))
    {
        return false;
    }

    if (building->resistance > 1)
    {
        building->resistance--;
        return false;
    }

    building->resistance = 4;

    if ((building->name.at(craterStage) < '1') || (building->name.at(craterStage) >= '3'))
    {
        return false;
    }

    Building next = *building;
    next.name.at(craterStage)++;
    next.cost = building->ruinCost;

    if (!footprint(&next, map.buildingArchive.asFile()))
    {
        return false;
    }

    apply(map, building, FootprintMode::Remove);
    *building = next;
    apply(map, building, FootprintMode::Install);
    return true;
}

/* Both combat and restored wrecks block ground travel. A neighbouring footprint cannot
   occupy column zero, but the anchor can. */
void markWreck(Map & map, const UnitType & unitType, Position position, int direction)
{
    const UnitClass unitClass = unitType.unitClass();

    Tile * anchor = mapTile(map, position.x, position.y);

    if ((unitClass < UnitClass::Walker) || (unitClass == UnitClass::Bike) || (anchor == nullptr))
    {
        return;
    }

    anchor->sealed = true;
    position.facing = direction;
    forEachExtraTile(unitType,
                     position,
                     [&map](Position tilePosition)
                     {
                         Tile * tile = mapTile(map, tilePosition.x, tilePosition.y);

                         if ((tilePosition.x > 0) && (tile != nullptr))
                         {
                             tile->sealed = true;
                         }
                     });
}

bool restoreBuildings(Reader * reader, Map & map)
{
    std::vector<save_io::battle_file::BuildingRecord> records;
    save_io::RecordReader{*reader}.counted<uint16_t>(records);
    return !reader->failed && restoreBuildings(records, map);
}

bool restoreBuildings(std::span<const save_io::battle_file::BuildingRecord> records, Map & map)
{
    for (int i = map.buildings - 1; i >= 0; i--)
    {
        apply(map, &map.objects.at(i), FootprintMode::Remove);
    }

    map.objects = {};

    if (!building_io::restore(records, map))
    {
        return false;
    }

    for (int i = 0; i < map.buildings; i++)
    {
        Building * building = &map.objects.at(i);

        if ((mapTile(map, building->x, building->y) == nullptr) || !footprint(building, map.buildingArchive.asFile()))
        {
            return false;
        }

        apply(map, building, FootprintMode::Install);
    }

    return true;
}

bool readBuildings(const char * root, Map & map)
{
    if (map.buildings == 0)
    {
        return true;
    }

    if (!readAsset(root, "bdg.muk", &map.buildingArchive))
    {
        return false;
    }

    bool ok = true;

    for (int i = 0; ok && (i < map.buildings); i++)
    {
        ok = footprint(&map.objects.at(i), map.buildingArchive.asFile());

        if (ok)
        {
            apply(map, &map.objects.at(i), FootprintMode::Install);
        }
    }

    return ok;
}

FootprintTile nextFootprintTile(const Building & building, Reader & reader)
{
    const int dx = static_cast<int16_t>(word(&reader));
    const int dy = static_cast<int16_t>(word(&reader));
    const int height = static_cast<int16_t>(word(&reader));
    const int crossings = word(&reader);
    // Offsets are stored for an odd column. From an even one, odd columns lie one row lower.
    const int shift = static_cast<int>((binary::parity(building.x) == 0) && (binary::parity(dx) != 0));
    return {.x = building.x + dx, .y = building.y + dy + shift, .height = height, .crossings = crossings};
}
