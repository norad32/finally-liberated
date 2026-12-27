#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>

struct MatchState;
struct Position;
struct Unit;

namespace occupancy_rules
{

inline constexpr int outerCells = 24;
inline constexpr unsigned hiddenTag = 0x20000000U;
inline constexpr unsigned smallTag = 0x40000000U;

} // namespace occupancy_rules

/* Project the other units for a formation search without mutating the
   live map. During execution their in-flight steps reserve both cells. */
enum class Occupancy : uint8_t
{
    Ignore,
    Live,
    Project,
    Vacate,
    Cover,
    Penalize,
};

struct Occupant
{
    const Unit * unit{};
    uint32_t tags{};
};

namespace routes
{

[[nodiscard]] bool small(const Unit * movingUnit);
[[nodiscard]] bool sameDetachment(const Unit * left, const Unit * right);

// The direction in which a large unit at this position reaches the tile, or -1.
[[nodiscard]] int spoke(const Unit * unit, Position position, int x, int y);
[[nodiscard]] Occupant occupant(const MatchState * session, const Unit * movingUnit, int x, int y, Occupancy mode);
[[nodiscard]] const Unit * resident(const MatchState * session, const Unit * movingUnit, int x, int y, Occupancy mode);
void clearFootprint(MatchState * session, const Unit * unit);

} // namespace routes

Position ringCell(Position center, int parity, int i);
const Unit * routeBlocker(const MatchState * session, const Unit * movingUnit, int x, int y);
uint32_t occupancyAt(const Unit * unit, int x, int y, bool project, int viewer);
void retainFootprint(MatchState * session, Unit * unit, int direction);
