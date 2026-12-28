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

int threatInLineOfSight(const Battlefield & battlefield, int armyIndex, const uint8_t * threats);

[[nodiscard]] int spacingScore(const Battlefield & battlefield, const Unit & unit, Position position, uint32_t ignored);

[[nodiscard]] int terrainScore(const Cell & cell);

enum class OwnObjectives : uint8_t
{
    CountLess,
    CountFully,
};

[[nodiscard]] int objectiveScore(const Battlefield & battlefield, int armyIndex, Position position, OwnObjectives own);
