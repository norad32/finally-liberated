#pragma once

#include <cstdint>

struct Battlefield;
struct Cell;
struct Position;
struct Unit;

namespace tile_score
{

inline constexpr int inwardWeight = 8;
inline constexpr int terrainBonus = 25;
inline constexpr int positionWeight = 50;

} // namespace tile_score

int threatInLineOfSight(const Battlefield & battlefield, int side, const uint8_t * threats);

// Up to three friendly units nearby raise the score. Direct neighbours lower it.
// Units with an ignored flag don't count.
[[nodiscard]] int spacingScore(const Battlefield & battlefield, const Unit & unit, Position position, uint32_t ignored);

[[nodiscard]] int terrainScore(const Cell & cell);

// Objectives nearby raise the score. Those the army already holds count less.
enum class OwnObjectives : uint8_t
{
    CountLess,
    CountFully,
};

[[nodiscard]] int objectiveScore(const Battlefield & battlefield, int side, Position position, OwnObjectives own);
