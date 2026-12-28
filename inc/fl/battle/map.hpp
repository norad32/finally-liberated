#pragma once

#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/buffer.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace save_io::battle_file
{

struct StructureRecord;

} // namespace save_io::battle_file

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
    uint8_t highFlags;
    uint16_t crossings;
    bool road;
    bool outside;
    bool sealed;
    bool objective;
    bool reserved;
    uint16_t retainedTags; /* bits 20..31 left by a displaced footprint */
};

struct Structure
{
    std::array<char, map_limits::structureNameBytes> name;
    int originX;
    int originY;
    int width;
    int height;
    Reader parts;
    Reader footprint;
    int16_t x;
    int16_t y;
    uint32_t cost;
    uint32_t ruinCost;
    uint32_t damage;
    uint32_t collapseSet;
    uint32_t collapseAction;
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
bool loadMap(const char * root, const char * name, Map & map);
bool restoreStructures(Reader * reader, Map & map);
bool restoreStructures(std::span<const save_io::battle_file::StructureRecord> records, Map & map);
Structure * findDamageable(Map & map, int x, int y);
void markWreck(Map & map, const UnitType & unitType, Position position, int direction);
bool canDigIn(const Map & map, int x, int y);
void freeMap(Map & map);
// Tiles are stored by column, with a few hidden rows above and below the map.
[[nodiscard]] inline int cellIndex(const Map & map, int x, int y)
{
    return (x * map.height) + y + map_limits::rowBias;
}

// Null outside the map.
[[nodiscard]] const Cell * mapCell(const Map & map, int x, int y);
[[nodiscard]] Cell * mapCell(Map & map, int x, int y);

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
[[nodiscard]] int groundY(const Map & map, Position position);
[[nodiscard]] int screenY(const Map & map, Position position);
