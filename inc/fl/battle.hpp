#pragma once

#include "fl/battle/army.hpp"
#include "fl/battle/grid.hpp"   // IWYU pragma: export
#include "fl/battle/limits.hpp" // IWYU pragma: export
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

struct MatchState;
struct Unit;

namespace board
{

inline constexpr unsigned directionMask = 7U;
inline constexpr unsigned elevationMask = 0x70U;
inline constexpr unsigned setMask = 15U;
inline constexpr int firstFlatTile = 15;
inline constexpr int advancing = 0x30;
inline constexpr int charging = 0x50;
inline constexpr int defending = 0x60;
inline constexpr int wreck = 0x400;
inline constexpr int dugIn = 0x1000;
inline constexpr int diagonalCrossing = 8;
[[nodiscard]] constexpr int withHeading(int pose, int direction) noexcept
{
    return static_cast<int>((static_cast<unsigned>(pose) & ~directionMask) | static_cast<unsigned>(direction));
}
inline constexpr int tilePixels = 32;
inline constexpr int halfTile = tilePixels / 2;
inline constexpr int quarterTile = halfTile / 2;
inline constexpr int tileArea = tilePixels * tilePixels;
inline constexpr int fullZoom = 8;
inline constexpr int west = 6;
inline constexpr int wildcard = 35;
inline constexpr int fortress = 35;
inline constexpr int dieSides = 6;
inline constexpr int percent = 100;
inline constexpr int cruiseAltitude = 256;
inline constexpr int digPose = 0x804;
inline constexpr int stepDelayMs = 150;
inline constexpr unsigned terrainMask = 7U;
inline constexpr int elevationStep = 16;
[[nodiscard]] constexpr int risePixels(int bank) noexcept
{
    constexpr int halfStep = elevationStep / 2;

    if (bank == 1)
    {
        return -halfStep;
    }

    return bank == 2 ? halfStep : 0;
}
inline constexpr unsigned heightMask = 0xf0U;
inline constexpr unsigned visibleTile = 128U; // In a map filled by a sight or influence scan.

[[nodiscard]] constexpr int opposite(int heading) noexcept
{
    return static_cast<int>(static_cast<unsigned>(heading) ^ 4U);
}

[[nodiscard]] constexpr int standing(int direction) noexcept
{
    constexpr unsigned standingBit = 16U;
    return static_cast<int>(standingBit | static_cast<unsigned>(direction));
}

} // namespace board

/* Mounted pairs share the five-slot squad layout with infantry, but allocate only the
   first child and the leader. */
inline int squadSize(const UnitType * unitType)
{
    constexpr unsigned mountedPair = 8;
    constexpr unsigned kindMask = 15U;
    const unsigned kind = (unitType->flags >> 4U) & kindMask;

    if (kind == 1)
    {
        return board::squadMembers;
    }

    return ((kind == 3) || (kind == mountedPair)) ? 2 : 1;
}

struct TileSet
{
    int count{};
    int kind{};
    storage::Buffer<uint16_t> pixels;
    storage::Buffer<uint16_t> colors;
    storage::Buffer<uint8_t> terrain;
};

struct Cell
{
    uint16_t flags;
    uint8_t terrain;
    uint8_t feature;
    uint8_t secondary;
    uint8_t high_flags;
    uint16_t crossings;
    bool road;
    bool outside;
    bool sealed;
    bool objective;
    bool reserved;
    uint16_t retained_tags; /* bits 20..31 left by a displaced footprint */
};

struct Structure
{
    std::array<char, map_limits::structureNameBytes> name;
    int origin_x;
    int origin_y;
    int width;
    int height;
    Reader parts;
    Reader footprint;
    int16_t x;
    int16_t y;
    uint32_t cost;
    uint32_t ruin_cost;
    uint32_t damage;
    uint32_t collapse_set;
    uint32_t collapse_action;
    uint8_t flags;
    uint8_t resistance;
};

struct Area
{
    uint8_t x;
    uint8_t y;
    uint8_t dx;
    uint8_t dy;
    uint32_t image;
    std::array<uint32_t, 3> actions;
    uint32_t terrain;
};

struct Map
{
    bool fullWidth{};

    [[nodiscard]] int viewWidth() const noexcept { return fullWidth ? canvas::width : viewport::width; }

    int width{};
    int height{};
    std::array<TileSet, map_limits::mapSlots> sets;
    storage::Buffer<Cell> cells;
    /* Both out-of-bounds column pairs alias one unshifted column. Off-map building footprints
       can write to it. */
    std::array<Cell, map_limits::maxColumns + 2> edge{};
    bool city{};
    bool stale{};             // Structures have changed since the map was drawn.
    bool markAllStructures{}; // Shows every structure as occupied.
    int structures{};
    int areas{};
    storage::Buffer<Structure> objects;
    storage::Buffer<Area> decorations;
    Asset buildings;
};

namespace board
{

inline constexpr int blockedTerrain = 5;
inline constexpr int buildingTerrain = 6;
inline constexpr int fieldTerrain = 7;

// The low three bits select a heading; higher bits carry pose flags.
[[nodiscard]] constexpr int heading(int facing) noexcept
{
    return binary::masked(facing, directionMask);
}
[[nodiscard]] constexpr int terrainKind(int terrain) noexcept
{
    return binary::masked(terrain, terrainMask);
}

} // namespace board

// Packed version-1090 fields shared with the regional scenario files.
// A company has two variable-length labels before its fixed record.
namespace regiment_field
{

inline constexpr size_t cursor = record_size::titleBytes + 1;
inline constexpr size_t count = cursor + 1;
inline constexpr size_t presence = count + 4;
inline constexpr size_t region = presence + 2;
inline constexpr size_t actions = region + 1;
inline constexpr size_t grid = actions + 1;
inline constexpr size_t gridBytes = map_limits::detachmentSlots * record_size::unitsPerCard * 4 * sizeof(uint32_t);
inline constexpr size_t bytes = grid + gridBytes;
inline constexpr size_t companyMask = count + 3;
inline constexpr size_t leaderTail = companyMask + 2;
inline constexpr size_t leaderTailBytes = map_limits::leaderBytes - cursor;
inline constexpr size_t serial = leaderTail + leaderTailBytes;
inline constexpr size_t companyBytes = serial + 3;
inline constexpr size_t detachmentBytes = 35;
inline constexpr unsigned slotMask = 15U;
inline constexpr int liveBits = 24;
inline constexpr unsigned liveMask = 0xffffffU;
inline constexpr unsigned firstUnitBit = 0x800000U;
[[nodiscard]] constexpr unsigned liveUnits(int unitCount) noexcept
{
    return liveMask & (liveMask << static_cast<unsigned>(liveBits - unitCount));
}
[[nodiscard]] constexpr unsigned unitBit(int index) noexcept
{
    return firstUnitBit >> static_cast<unsigned>(index);
}
inline constexpr unsigned stacked = 128U;
inline constexpr unsigned countMask = stacked - 1;
inline constexpr unsigned mobile = 16U;
inline constexpr size_t packedRegimentBytes = 4130;
inline constexpr size_t packedCompanyBytes = 66;
static_assert(bytes == packedRegimentBytes && companyBytes == packedCompanyBytes);

} // namespace regiment_field

// The live mask is big-endian; the adjacent detachment card ID is little-endian.
namespace reserve_field
{

inline constexpr size_t name = 2;
inline constexpr size_t strength = name + record_size::titleBytes;
inline constexpr size_t high = strength + 1;
inline constexpr size_t middle = high + 1;
inline constexpr size_t low = middle + 1;
inline constexpr size_t keyLow = low + 1;
inline constexpr size_t keyHigh = keyLow + 1;
inline constexpr size_t status = keyHigh + 1;
inline constexpr size_t understrength = status + 1;
inline constexpr size_t region = understrength + 1;
static_assert(region + 1 == regiment_field::detachmentBytes);

} // namespace reserve_field

struct Regiment
{
    std::array<size_t, 4> companyOffset;
    std::array<int16_t, map_limits::detachmentSlots> keys;
    std::array<uint8_t, map_limits::detachmentSlots> slots;
    std::array<uint8_t, map_limits::detachmentSlots> strength;
    std::array<uint8_t, map_limits::detachmentSlots> company;
    uint8_t companies;
    std::array<uint32_t, map_limits::detachmentSlots> live;
    std::array<uint8_t, map_limits::detachmentSlots> serial;
    std::array<uint8_t, map_limits::detachmentSlots> experience;
    std::array<std::array<uint8_t, map_limits::leaderBytes>, 4> leaders;
    std::array<uint8_t, 4> cursor;
    std::array<uint8_t, 4> next_serial;
    std::array<uint8_t, map_limits::detachmentSlots> tail;
    std::array<size_t, map_limits::detachmentSlots> slot_offset;
    std::array<std::array<char, record_size::rosterNameBytes>, map_limits::detachmentSlots> names;
    std::array<std::array<std::array<char, record_size::titleBytes>, 2>, 4> labels;
    using Strip = std::array<Position, record_size::unitsPerCard>;
    std::array<Strip, map_limits::detachmentSlots> strips;
    int detachmentCount;
};

struct Region
{
    std::array<char, map_limits::regionTextBytes> label;
    std::array<char, map_limits::regionTextBytes> text;
    std::array<char, map_limits::regionTextBytes> map;
    int8_t income;
    std::array<int8_t, record_size::directions> neighbors;
    int32_t x;
    int32_t y;
    uint16_t scenario;
    std::array<uint32_t, map_limits::rewardSlots> rewards;
    uint32_t reward_count;
    std::array<std::array<uint32_t, 2>, map_limits::objectiveSlots> objectives;
    uint32_t objective_count;
    uint8_t enemies;
    uint8_t chosen;
    bool stacked;
    bool resident_defeated;
    Regiment enemy;
    /* Validated, unchanged sections of the source v0x410 records. */
    Reader prefix;
    Reader garrison;
    Reader retained;
    Reader suffix;
    /* A mobile regiment keeps its own companies, but borrows the
       deployment grid of the static regiment at its current location. */
    Reader mobile;
    int mobileCardKey;
    uint8_t mobile_kind;
    uint32_t scenes;
    uint8_t retained_count;
};

bool readRegions(Reader * r, std::array<Region, map_limits::regionCount> & regions, Random * rng, const Catalog * catalog);
bool readRegiment(Reader * r, Regiment * dest, const Catalog * catalog);
bool readRegionalCompany(Reader * r, Regiment * dest, int index, const uint8_t * army, const Catalog * catalog);
bool readDetachment(Reader * r, Regiment * dest, int i, int j, const uint8_t * army, const Catalog * catalog);
bool loadMap(const char * root, const char * name, Map * map);
bool restoreStructures(Reader * r, Map * map);
Structure * findStructure(Map * map, int x, int y);
Structure * findDamageable(Map * map, int x, int y);
bool damageObject(Map * map, Structure * structure);
bool updateCrater(Map * map, int x, int y, Structure * structure, char theme);
void markWreck(Map * map, const UnitType * unitType, Position position, int direction);
void markObjects(Map * map);
bool canDigIn(const Map * map, int x, int y);
void freeMap(Map * map);
// Tiles are stored by column, with a few hidden rows above and below the map.
[[nodiscard]] inline int cellIndex(const Map & map, int x, int y)
{
    return (x * map.height) + y + map_limits::rowBias;
}

// Null outside the map.
[[nodiscard]] const Cell * mapCell(const Map * map, int x, int y);
[[nodiscard]] Cell * mapCell(Map * map, int x, int y);

// Calls action(tile) for each tile a large vehicle covers besides its own.
template <typename Action>
void forEachExtraTile(const UnitType & type, Position position, Action action)
{
    if ((type.flags & unit_type_flag::wide) == 0U)
    {
        return;
    }

    const unsigned mask = type.facing.at(board::heading(position.facing));

    for (int direction = 0; direction < board::directions; direction++)
    {
        if ((mask & binary::bit(direction)) != 0U)
        {
            action(board::adjacent(position, direction));
        }
    }
}

// Both return unscaled map pixels. Only ground placement checks the terrain set kind on slopes.
[[nodiscard]] int groundY(const Map * map, Position position);
[[nodiscard]] int screenY(const Map * map, Position position);
bool lineOfSight(const Map * map, int x, int y, int z, int tx, int ty, int tz);

void scanVisibility(MatchState * session, Unit * movingUnit);

// The height in elevation levels from which a unit sees and is seen.
int sightHeight(const Unit & unit);
bool traceField(const Map * map, int x, int y, int tx, int ty, int * hitX, int * hitY, bool field);
bool sightRay(const Map * map, int x, int y, int tx, int ty, int weight, int skip, uint8_t * seen);
int tileSight(const Map * map, int x, int y, int radius, int minimum, uint8_t * seen);
void drawTerrain(Surface * s, const Map * map, int left, int top, int zoom, bool grid, File font);
bool pickCell(const Map * map, int left, int top, int zoom, int px, int py, int * x, int * y);
