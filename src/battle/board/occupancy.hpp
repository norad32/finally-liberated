#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>

struct Battlefield;
struct Position;
struct Unit;

namespace occupancy_rules
{

inline constexpr int outerTiles = 24;
inline constexpr unsigned hiddenTag = 0x20000000U;
inline constexpr unsigned smallTag = 0x40000000U;

} // namespace occupancy_rules

/* Project the other units for a formation search without mutating the
   live map. During execution their in-flight steps reserve both tiles. */
enum class Occupancy : uint8_t
{
    Ignore,
    Live,
    Project,
    Vacate,
    Cover,
    Penalise,
};

struct Occupant
{
    const Unit * unit{};
    uint32_t tags{};
};

namespace routes
{

[[nodiscard]] int spoke(const Unit & unit, Position position, int x, int y);
[[nodiscard]] Occupant occupant(const Battlefield & battlefield, const Unit & movingUnit, int x, int y, Occupancy mode);
[[nodiscard]] const Unit * resident(const Battlefield & battlefield, const Unit & movingUnit, int x, int y, Occupancy mode);
void clearFootprint(Battlefield & battlefield, const Unit & unit);

} // namespace routes

Position ringTile(Position centre, int parity, int i);
const Unit * routeBlocker(const Battlefield & battlefield, const Unit & movingUnit, int x, int y);
uint32_t occupancyAt(const Unit & unit, int x, int y, bool project, int viewer);
void retainFootprint(Battlefield & battlefield, Unit & unit, int direction);
