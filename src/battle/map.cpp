#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace map_rules
{

constexpr int tilesPerSet = 128;
constexpr int tileBytes = 2051;
constexpr unsigned redGreen = 0x7fe0U;
constexpr unsigned blue = 31U;
constexpr int structureBytes = 34;
constexpr int structureNameBytes = 8;
constexpr int areaBytes = 35;
constexpr int lastTerrain = 7;
constexpr int keyBytes = 13;
constexpr int tagBytes = 40;
constexpr unsigned crossing = 8U;
constexpr unsigned featureMask = 15U;
constexpr unsigned crossingMask = 0xfffU;
constexpr int blockedTerrain = 5;
constexpr int openTerrain = 6;
constexpr int holeSuffixBytes = 5;
constexpr int craterStage = 6;
constexpr int excludedKind = 8;
constexpr int bottomMargin = 9;
constexpr unsigned edgeTerrain = 5U;
constexpr int mapExtent = 128;
constexpr unsigned headerBytes = 176U;
constexpr int tilePathBytes = 20;
constexpr int signatureLength = 26;
constexpr int version = 50;

} // namespace map_rules

namespace
{

bool tiles(Reader reader, TileSet * set, int slot)
{
    static constexpr auto signature = std::to_array("Tileset (C) 1996 HDI Ver 3.00\x1a");
    const uint8_t * tag = take(&reader, sizeof signature - 1);

    if ((tag == nullptr) || (memcmp(tag, signature.data(), sizeof signature - 1) != 0))
    {
        return false;
    }

    set->count = binary::signedDword(&reader);
    set->kind = binary::signedDword(&reader);

    if ((set->count < 1) || (set->count > map_rules::tilesPerSet) || ((slot != 0) && (set->kind == 2)) ||
        (reader.left < static_cast<size_t>(set->count) * map_rules::tileBytes))
    {
        return false;
    }

    set->pixels.allocate(static_cast<size_t>(set->count) * board::tileArea);
    set->colors.allocate(set->count);
    set->terrain.allocate(set->count);

    if (!set->pixels || !set->terrain || !set->colors)
    {
        return false;
    }

    for (int i = 0; i < set->count * board::tileArea; i++)
    {
        const uint16_t v = word(&reader);
        set->pixels.at(i) =
            static_cast<uint16_t>(((unsigned{v} & map_rules::redGreen) << 1U) | (unsigned{v} & map_rules::blue));
    }

    for (int i = 0; i < set->count; i++)
    {
        set->colors.at(i) = word(&reader);
    }

    for (int i = 0; i < set->count; i++)
    {
        set->terrain.at(i) = byte(&reader);
    }

    return !reader.failed;
}

bool structures(Reader * reader, Map * map)
{
    map->structures = word(reader);

    if (reader->failed || (static_cast<size_t>(map->structures) > reader->left / map_rules::structureBytes))
    {
        return false;
    }

    map->objects.allocate(map->structures);

    if ((map->structures != 0) && !map->objects)
    {
        return false;
    }

    for (int i = 0; i < map->structures; i++)
    {
        Structure * structure = &map->objects.at(i);
        memcpy(structure->name.data(), take(reader, map_rules::structureNameBytes), map_rules::structureNameBytes);
        structure->x = binary::signedWord(reader);
        structure->y = binary::signedWord(reader);
        structure->cost = dword(reader);
        structure->ruin_cost = dword(reader);
        structure->damage = dword(reader);
        structure->flags = byte(reader);
        structure->collapse_set = dword(reader);
        structure->collapse_action = dword(reader);
        structure->resistance = byte(reader);
    }

    return !reader->failed;
}

bool areas(Reader * reader, Map * map)
{
    map->areas = word(reader);

    if (static_cast<size_t>(map->areas) > reader->left / map_rules::areaBytes)
    {
        return false;
    }

    map->decorations.allocate(map->areas);

    if ((map->areas != 0) && !map->decorations)
    {
        return false;
    }

    for (int i = 0; i < map->areas; i++)
    {
        Area * area = &map->decorations.at(i);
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
        area->field28 = dword(reader);
        area->enabled = dword(reader);

        for (int j = 0; j < 3; j++)
        {
            area->attributes.at(j) = byte(reader);
        }

        /* Decorations follow building footprints. UINT32_MAX preserves the previous movement cost. */
        if (area->terrain != UINT32_MAX)
        {
            if ((area->terrain > map_rules::lastTerrain) || (mapCell(map, area->x, area->y) == nullptr))
            {
                return false;
            }

            Cell * cell = &map->cells.at((area->x * map->height) + area->y + map_limits::rowBias);
            cell->terrain = (cell->terrain & ~board::terrainMask) | area->terrain;
        }
    }

    return !reader->failed;
}

/* BDG v3. The part array precedes the staggered footprint. */
bool footprint(Structure * structure, File archive)
{
    std::array<char, map_rules::keyBytes> key{};
    text::write(key, "%.8s.bdg", structure->name.data());
    Reader reader = archiveMember(archive, key.data());
    const uint8_t * tag = take(&reader, map_rules::tagBytes);

    if ((tag == nullptr) || (memcmp(tag, "(C) 1996 H.D.I. Version 3.00 Structures\x1a", map_rules::tagBytes) != 0))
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
    structure->origin_x = static_cast<int16_t>(word(&reader));
    structure->origin_y = static_cast<int16_t>(word(&reader));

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

void apply(Map * map, Structure * structure, FootprintMode mode)
{
    Reader reader = structure->footprint;

    if (mode == FootprintMode::Mark)
    {
        structure->flags &= ~map_rules::crossing;
    }

    while (reader.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&reader));
        const int dy = static_cast<int16_t>(word(&reader));
        const int height = static_cast<int16_t>(word(&reader));
        const int crossings = word(&reader);
        const int x = structure->x + dx;
        const int y = structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0));

        if ((mode == FootprintMode::Mark) && (height / 2 == 0))
        {
            break;
        }

        Cell * cell{};

        if (mapCell(map, x, y) != nullptr)
        {
            cell = &map->cells.at((x * map->height) + y + map_limits::rowBias);
        }
        else if ((mode != FootprintMode::Mark) && ((x < 0) || (x >= map->width)) && (x >= -2) && (x <= map->width + 1) &&
                 (y >= 0) && (y < map->height + 2))
        {
            cell = &map->edge.at(y);
        }
        else
        {
            continue;
        }

        if (mode == FootprintMode::Mark)
        {
            if (cell->outside)
            {
                continue;
            }

            structure->flags = map_rules::crossing;
            break;
        }

        /* The sentinel rejects tile changes, but its extra word still receives the crossing mask
           and movement cost. */
        if (cell->flags != board::firstFlatTile)
        {
            const unsigned bits = static_cast<unsigned>(height * std::to_underlying(mode));
            cell->feature = (bits & map_rules::featureMask) << 4U;
            cell->high_flags |= bits >> 4U;
            cell->road = binary::masked(structure->flags, 4U) != 0;
        }

        constexpr unsigned crossingFlag = 0x8000U;
        cell->crossings = static_cast<uint16_t>(static_cast<unsigned>(crossings) | crossingFlag);
        cell->terrain =
            (cell->terrain & ~board::terrainMask) |
            ((binary::masked(crossings, map_rules::crossingMask) != 0) ? structure->cost : map_rules::blockedTerrain);
    }
}

} // namespace

void markObjects(Map * map)
{
    for (int i = 0; i < map->structures; i++)
    {
        apply(map, &map->objects.at(i), FootprintMode::Mark);
    }
}

bool coverAllowed(const Map * map, int x, int y)
{
    const Cell * cell = mapCell(map, x, y);
    return !map->city && (cell != nullptr) && (board::terrainKind(cell->terrain) != 2) &&
           (board::terrainKind(cell->terrain) != map_rules::openTerrain);
}

/* The most recently installed footprint wins an overlap. */
namespace
{

Structure * structureAt(Map * map, int x, int y, bool damageable)
{
    for (int i = map->structures - 1; i >= 0; i--)
    {
        Structure * structure = &map->objects.at(i);

        if (damageable && (structure->damage == 0U))
        {
            continue;
        }

        Reader cells = structure->footprint;

        while (cells.left != 0U)
        {
            const int dx = static_cast<int16_t>(word(&cells));
            const int dy = static_cast<int16_t>(word(&cells));
            take(&cells, 4);

            if ((structure->x + dx == x) &&
                (structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0)) == y))
            {
                return structure;
            }
        }
    }

    return nullptr;
}

} // namespace

Structure * findStructure(Map * map, int x, int y)
{
    return structureAt(map, x, y, false);
}

Structure * findDamageable(Map * map, int x, int y)
{
    return structureAt(map, x, y, true);
}

bool damageObject(Map * map, Structure * structure)
{
    Structure ruin = *structure;
    const size_t n = strlen(ruin.name.data());

    if ((n == 0U) || (ruin.name.at(n - 1) != '0'))
    {
        return false;
    }

    ruin.name.at(n - 1) = '1';
    ruin.cost = structure->ruin_cost;
    ruin.damage = 0;

    if (!footprint(&ruin, map->buildings.asFile()))
    {
        return false;
    }

    apply(map, structure, FootprintMode::Remove);
    /* The ruin can be smaller. Reprice every original cell first. */
    Reader reader = structure->footprint;

    while (reader.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&reader));
        const int dy = static_cast<int16_t>(word(&reader));
        take(&reader, 4);
        const int x = structure->x + dx;
        const int y = structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0));

        if (mapCell(map, x, y) == nullptr)
        {
            continue;
        }

        Cell * c = &map->cells.at((x * map->height) + y + map_limits::rowBias);
        c->terrain = (c->terrain & ~board::terrainMask) | ruin.cost;
    }

    *structure = ruin;
    apply(map, structure, FootprintMode::Install);
    return true;
}

/* A fresh hole is scenery only. The cost and crossing mask change when the second blast
   exhausts its initial resistance. */
bool updateCrater(Map * map, int x, int y, Structure * structure, char theme)
{
    if (structure == nullptr)
    {
        if ((map->structures >= UINT16_MAX) || (mapCell(map, x, y) == nullptr))
        {
            return false;
        }

        Structure newHole = {
            .name = {"A_HOLE1"},
            .x = static_cast<int16_t>(x),
            .y = static_cast<int16_t>(y),
            .ruin_cost = 1,
            .collapse_set = UINT32_MAX,
            .collapse_action = UINT32_MAX,
            .resistance = 2,
        };
        newHole.name.front() = theme;

        if (!footprint(&newHole, map->buildings.asFile()))
        {
            return false;
        }

        storage::Buffer<Structure> list{static_cast<size_t>(map->structures) + 1};

        if (!list)
        {
            return false;
        }

        std::copy_n(map->objects.data(), map->structures, list.data());
        list.at(map->structures++) = newHole;
        map->objects = std::move(list);
        return true;
    }

    if (memcmp(&structure->name.at(1), "_HOLE", map_rules::holeSuffixBytes) != 0)
    {
        return false;
    }

    if (structure->resistance > 1)
    {
        structure->resistance--;
        return false;
    }

    structure->resistance = 4;

    if ((structure->name.at(map_rules::craterStage) < '1') || (structure->name.at(map_rules::craterStage) >= '3'))
    {
        return false;
    }

    Structure next = *structure;
    next.name.at(map_rules::craterStage)++;
    next.cost = structure->ruin_cost;

    if (!footprint(&next, map->buildings.asFile()))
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
void markWreck(Map * map, const UnitType * unitType, Position position, int direction)
{
    const int kind = unit_type_flag::kind(unitType->flags);

    if ((kind < 4) || (kind == map_rules::excludedKind) || (mapCell(map, position.x, position.y) == nullptr))
    {
        return;
    }

    map->cells.at((position.x * map->height) + position.y + map_limits::rowBias).sealed = true;

    if ((unitType->flags & unit_type_flag::wide) == 0U)
    {
        return;
    }

    const unsigned mask = unitType->facing.at(binary::masked(direction, 7U));

    for (int d = 0; d < board::directions; d++)
    {
        if ((mask & binary::bit(d)) == 0U)
        {
            continue;
        }

        const int x = position.x + step_x.at(d);
        const int y = position.y + step_y.at(binary::parity(position.x)).at(d);

        if ((x > 0) && (mapCell(map, x, y) != nullptr))
        {
            map->cells.at((x * map->height) + y + map_limits::rowBias).sealed = true;
        }
    }
}

bool restoreStructures(Reader * reader, Map * map)
{
    for (int i = map->structures - 1; i >= 0; i--)
    {
        apply(map, &map->objects.at(i), FootprintMode::Remove);
    }

    map->objects = {};

    if (!structures(reader, map))
    {
        return false;
    }

    for (int i = 0; i < map->structures; i++)
    {
        Structure * structure = &map->objects.at(i);

        if ((mapCell(map, structure->x, structure->y) == nullptr) || !footprint(structure, map->buildings.asFile()))
        {
            return false;
        }

        apply(map, structure, FootprintMode::Install);
    }

    return true;
}

namespace
{

bool buildings(const char * root, Map * map)
{
    if (map->structures == 0)
    {
        return true;
    }

    if (!readAsset(root, "bdg.muk", &map->buildings))
    {
        return false;
    }

    bool ok = true;

    for (int i = 0; ok && (i < map->structures); i++)
    {
        ok = footprint(&map->objects.at(i), map->buildings.asFile());

        if (ok)
        {
            apply(map, &map->objects.at(i), FootprintMode::Install);
        }
    }

    return ok;
}

void markEdges(Map * map)
{
    for (int x = 0; x < map->width; x++)
    {
        const auto column = map->cells.view().subspan(static_cast<size_t>(x) * map->height, map->height);

        for (int edge = 0; edge < 2; edge++)
        {
            for (int i = 0; i < map->height; i++)
            {
                const int j = (edge != 0) ? map->height - 1 - i : i;
                Cell * cell = &storage::at(column, j);
                const int py = ((j - map_limits::rowBias) * 32) - (binary::parity(x) * 16) -
                               binary::masked(cell->flags, board::elevationMask);

                if ((edge != 0) ? py <= (map->height - map_rules::bottomMargin) * board::tilePixels : py >= 0)
                {
                    break;
                }

                cell->terrain = (cell->terrain & ~board::terrainMask) | map_rules::edgeTerrain;
                cell->feature = board::heightMask;
            }
        }

        if ((x == 0) || (x == map->width - 1))
        {
            for (int j = 0; j < map->height; j++)
            {
                auto & cell = storage::at(column, j);
                cell.terrain = (cell.terrain & ~board::terrainMask) | map_rules::edgeTerrain;
                cell.feature = board::heightMask;
            }
        }
    }
}

bool readMapGrid(Reader & reader, Map * map, const char * root)
{
    const uint32_t size = dword(&reader);
    map->width = word(&reader);
    map->height = word(&reader);

    if ((map->width < 2) || (map->width > map_rules::mapExtent) || (map->height <= 2 * map_limits::rowBias) ||
        (map->height > map_rules::mapExtent) ||
        (size != map_rules::headerBytes + (static_cast<unsigned>(map->width) * map->height)))
    {
        return false;
    }

    for (int i = 0; i < map_limits::mapSlots; i++)
    {
        const auto field = reader.read(map_limits::structureNameBytes);

        if (!field || (memchr(field->data(), 0, field->size()) == nullptr))
        {
            return false;
        }

        const auto label = text::field<map_limits::structureNameBytes>(*field);
        const char * name = label.data();

        if (i == 0)
        {
            map->city = (strncmp(name, "CITY", 4) == 0);
        }

        if (strcmp(name, "!empty!") == 0)
        {
            continue;
        }

        std::array<char, map_rules::tilePathBytes> path{};
        text::write(path, "til/%s.til", name);
        Asset asset;

        if (!readAsset(root, path.data(), &asset))
        {
            return false;
        }

        const bool ok = tiles(Reader{.p = asset.bytes, .left = asset.size, .failed = false}, &map->sets.at(i), i);
        asset = {};

        if (!ok)
        {
            return false;
        }
    }

    map->cells.allocate(static_cast<size_t>(map->width) * map->height);

    if (!map->cells)
    {
        return false;
    }

    for (int y = 0; y < map->height + 2; y++)
    {
        map->edge.at(y).flags = board::firstFlatTile;
    }

    for (int x = 0; x < map->width; x++)
    {
        for (int y = -map_limits::rowBias; y < map->height - map_limits::rowBias; y++)
        {
            Cell * cell = &map->cells.at((x * map->height) + y + map_limits::rowBias);
            cell->flags = word(&reader);
            const int slot = binary::masked(cell->flags, board::setMask);
            const int code = binary::masked((cell->flags >> 7U), 127U);

            if ((slot >= map_limits::mapSlots) || (code >= map->sets.at(slot).count))
            {
                return false;
            }

            cell->terrain = map->sets.at(slot).terrain.at(code);
        }
    }

    if (reader.failed || !structures(&reader, map) || !buildings(root, map) || !areas(&reader, map))
    {
        return false;
    }

    markEdges(map);
    return true;
}

bool mapBody(Reader reader, Map * map, const char * root)
{
    const uint8_t * tag = take(&reader, map_rules::tagBytes);

    if ((tag == nullptr) || (memcmp(tag, "Copyright H.D.I., Version ", map_rules::signatureLength) != 0) ||
        (word(&reader) != map_rules::version))
    {
        return false;
    }

    return readMapGrid(reader, map, root);
}

} // namespace

bool loadMap(const char * root, const char * name, Map * map)
{
    std::array<char, record_size::mapPathBytes + sizeof("mpp/") - 1> path{};
    Asset asset;

    if ((snprintf(path.data(), sizeof path, "mpp/%s", name) >= static_cast<int>(sizeof path)) ||
        !readAsset(root, path.data(), &asset))
    {
        return false;
    }

    Map m = {};

    if (!mapBody(Reader{.p = asset.bytes, .left = asset.size, .failed = false}, &m, root))
    {
        return false;
    }

    *map = std::move(m);
    return true;
}

const Cell * mapCell(const Map * map, int x, int y)
{
    if (!map->cells || (x < 0) || (x >= map->width) || (y < -map_limits::rowBias) || (y >= map->height - map_limits::rowBias))
    {
        return nullptr;
    }

    return &map->cells.at((x * map->height) + y + map_limits::rowBias);
}

void freeMap(Map * map)
{
    *map = Map{};
}
