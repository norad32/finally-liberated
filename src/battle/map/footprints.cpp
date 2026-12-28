#include "battle/map/footprints.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/buffer.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/archive.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/platform/files.hpp"
#include "fl/text.hpp"
#include "io/structures.hpp"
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
bool footprint(Structure * structure, File archive)
{
    std::array<char, keyBytes> key{};
    text::write(key, "%.8s.bdg", structure->name.data());
    Reader reader = archiveMember(archive, key.data());
    const uint8_t * tag = take(&reader, tagBytes);

    if ((tag == nullptr) || (memcmp(tag, "(C) 1996 H.D.I. Version 3.00 Structures\x1a", tagBytes) != 0))
    {
        return false;
    }

    structure->width = word(&reader);
    structure->height = word(&reader);
    const int parts = word(&reader);
    constexpr size_t partBytes = 12;
    const uint8_t * data = take(&reader, partBytes * parts);
    structure->parts = Reader{.p = data, .left = partBytes * parts, .failed = false};
    const int count = word(&reader);
    structure->originX = static_cast<int16_t>(word(&reader));
    structure->originY = static_cast<int16_t>(word(&reader));

    if (reader.failed || (reader.left != 2 * sizeof(uint32_t) * count))
    {
        return false;
    }

    structure->footprint = reader;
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

void apply(Map & map, Structure * structure, FootprintMode mode)
{
    Reader reader = structure->footprint;

    if (mode == FootprintMode::Mark)
    {
        structure->flags &= ~crossing;
    }

    while (reader.left != 0U)
    {
        const auto [x, y, height, crossings] = nextFootprintTile(*structure, reader);

        if ((mode == FootprintMode::Mark) && (height / 2 == 0))
        {
            break;
        }

        Cell * cell = mapCell(map, x, y);

        if ((cell == nullptr) && (mode != FootprintMode::Mark) && ((x < 0) || (x >= map.width)) && (x >= -2) &&
            (x <= map.width + 1) && (y >= 0) && (y < map.height + 2))
        {
            cell = &map.edge.at(y);
        }

        if (cell == nullptr)
        {
            continue;
        }

        if (mode == FootprintMode::Mark)
        {
            if (cell->outside)
            {
                continue;
            }

            structure->flags = crossing;
            break;
        }

        /* The sentinel rejects tile changes, but its extra word still receives the crossing mask
           and movement cost. */
        if (cell->flags != board::firstFlatTile)
        {
            const unsigned bits = static_cast<unsigned>(height * std::to_underlying(mode));
            cell->feature = (bits & featureMask) << 4U;
            cell->highFlags |= bits >> 4U;
            cell->road = binary::masked(structure->flags, 4U) != 0;
        }

        constexpr unsigned crossingFlag = 0x8000U;
        cell->crossings = static_cast<uint16_t>(static_cast<unsigned>(crossings) | crossingFlag);
        cell->terrain = (cell->terrain & ~board::terrainMask) |
                        ((binary::masked(crossings, crossingMask) != 0) ? structure->cost : board::blockedTerrain);
    }
}

} // namespace

void markObjects(Map & map)
{
    for (int i = 0; i < map.structures; i++)
    {
        apply(map, &map.objects.at(i), FootprintMode::Mark);
    }
}

namespace
{

/* The most recently installed footprint wins an overlap. */
Structure * structureAt(Map & map, int x, int y, bool damageable)
{
    for (int i = map.structures - 1; i >= 0; i--)
    {
        Structure * structure = &map.objects.at(i);

        if (damageable && (structure->damage == 0U))
        {
            continue;
        }

        Reader cells = structure->footprint;

        while (cells.left != 0U)
        {
            const FootprintTile tile = nextFootprintTile(*structure, cells);

            if ((tile.x == x) && (tile.y == y))
            {
                return structure;
            }
        }
    }

    return nullptr;
}

} // namespace

bool isCrater(const Structure & structure)
{
    return std::string_view{structure.name.data(), structure.name.size()}.substr(1).starts_with("_HOLE");
}

Structure * findStructure(Map & map, int x, int y)
{
    return structureAt(map, x, y, false);
}

Structure * findDamageable(Map & map, int x, int y)
{
    return structureAt(map, x, y, true);
}

bool damageObject(Map & map, Structure * structure)
{
    Structure ruin = *structure;
    const size_t n = strlen(ruin.name.data());

    if ((n == 0U) || (ruin.name.at(n - 1) != '0'))
    {
        return false;
    }

    ruin.name.at(n - 1) = '1';
    ruin.cost = structure->ruinCost;
    ruin.damage = 0;

    if (!footprint(&ruin, map.buildings.asFile()))
    {
        return false;
    }

    apply(map, structure, FootprintMode::Remove);
    /* The ruin can be smaller. Reprice every original cell first. */
    Reader reader = structure->footprint;

    while (reader.left != 0U)
    {
        const FootprintTile tile = nextFootprintTile(*structure, reader);
        Cell * cell = mapCell(map, tile.x, tile.y);

        if (cell != nullptr)
        {
            cell->terrain = (cell->terrain & ~board::terrainMask) | ruin.cost;
        }
    }

    *structure = ruin;
    apply(map, structure, FootprintMode::Install);
    return true;
}

/* A fresh hole is scenery only. The cost and crossing mask change when the second blast
   exhausts its initial resistance. */
bool updateCrater(Map & map, int x, int y, Structure * structure, char theme)
{
    if (structure == nullptr)
    {
        if ((map.structures >= UINT16_MAX) || (mapCell(map, x, y) == nullptr))
        {
            return false;
        }

        Structure newHole = {
            .name = {"A_HOLE1"},
            .x = static_cast<int16_t>(x),
            .y = static_cast<int16_t>(y),
            .ruinCost = 1,
            .collapseSet = UINT32_MAX,
            .collapseAction = UINT32_MAX,
            .resistance = 2,
        };
        newHole.name.front() = theme;

        if (!footprint(&newHole, map.buildings.asFile()))
        {
            return false;
        }

        storage::Buffer<Structure> list{static_cast<size_t>(map.structures) + 1};

        if (!list)
        {
            return false;
        }

        std::copy_n(map.objects.data(), map.structures, list.data());
        list.at(map.structures++) = newHole;
        map.objects = std::move(list);
        return true;
    }

    if (!isCrater(*structure))
    {
        return false;
    }

    if (structure->resistance > 1)
    {
        structure->resistance--;
        return false;
    }

    structure->resistance = 4;

    if ((structure->name.at(craterStage) < '1') || (structure->name.at(craterStage) >= '3'))
    {
        return false;
    }

    Structure next = *structure;
    next.name.at(craterStage)++;
    next.cost = structure->ruinCost;

    if (!footprint(&next, map.buildings.asFile()))
    {
        return false;
    }

    apply(map, structure, FootprintMode::Remove);
    *structure = next;
    apply(map, structure, FootprintMode::Install);
    return true;
}

/* Both combat and restored wrecks block ground travel. A neighboring footprint cannot
   occupy column zero, but the anchor can. */
void markWreck(Map & map, const UnitType & unitType, Position position, int direction)
{
    const UnitClass unitClass = unitType.unitClass();

    Cell * anchor = mapCell(map, position.x, position.y);

    if ((unitClass < UnitClass::Walker) || (unitClass == UnitClass::Bike) || (anchor == nullptr))
    {
        return;
    }

    anchor->sealed = true;
    position.facing = direction;
    forEachExtraTile(unitType,
                     position,
                     [&map](Position tile)
                     {
                         Cell * cell = mapCell(map, tile.x, tile.y);

                         if ((tile.x > 0) && (cell != nullptr))
                         {
                             cell->sealed = true;
                         }
                     });
}

bool restoreStructures(Reader * reader, Map & map)
{
    std::vector<save_io::battle_file::StructureRecord> records;
    save_io::RecordReader{*reader}.counted<uint16_t>(records);
    return !reader->failed && restoreStructures(records, map);
}

bool restoreStructures(std::span<const save_io::battle_file::StructureRecord> records, Map & map)
{
    for (int i = map.structures - 1; i >= 0; i--)
    {
        apply(map, &map.objects.at(i), FootprintMode::Remove);
    }

    map.objects = {};

    if (!structure_io::restore(records, map))
    {
        return false;
    }

    for (int i = 0; i < map.structures; i++)
    {
        Structure * structure = &map.objects.at(i);

        if ((mapCell(map, structure->x, structure->y) == nullptr) || !footprint(structure, map.buildings.asFile()))
        {
            return false;
        }

        apply(map, structure, FootprintMode::Install);
    }

    return true;
}

bool readBuildings(const char * root, Map & map)
{
    if (map.structures == 0)
    {
        return true;
    }

    if (!readAsset(root, "bdg.muk", &map.buildings))
    {
        return false;
    }

    bool ok = true;

    for (int i = 0; ok && (i < map.structures); i++)
    {
        ok = footprint(&map.objects.at(i), map.buildings.asFile());

        if (ok)
        {
            apply(map, &map.objects.at(i), FootprintMode::Install);
        }
    }

    return ok;
}

FootprintTile nextFootprintTile(const Structure & structure, Reader & reader)
{
    const int dx = static_cast<int16_t>(word(&reader));
    const int dy = static_cast<int16_t>(word(&reader));
    const int height = static_cast<int16_t>(word(&reader));
    const int crossings = word(&reader);
    // Offsets are stored for an odd column. From an even one, odd columns lie one row lower.
    const int shift = static_cast<int>((binary::parity(structure.x) == 0) && (binary::parity(dx) != 0));
    return {.x = structure.x + dx, .y = structure.y + dy + shift, .height = height, .crossings = crossings};
}
