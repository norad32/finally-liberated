#pragma once

#include "fl/battle/grid.hpp"
#include <cstdint>

struct Session;
struct Unit;

// Shared by deployment and the computer's choice of a tile.
namespace placement_rules
{

inline constexpr int blockedCost = 254;
inline constexpr int inwardWeight = 8;
inline constexpr int terrainBonus = 25;
inline constexpr int positionWeight = 50;
inline constexpr int objectiveRadius = 5;
inline constexpr int middleRadius = 10;
inline constexpr int outerRadius = 15;

} // namespace placement_rules

// Up to three friendly units nearby raise the score. Direct neighbours lower it.
// Units with an ignored flag don't count.
[[nodiscard]] int spacingScore(const Session & session, const Unit & unit, Position position, uint32_t ignored);
