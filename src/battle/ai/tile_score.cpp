#include "battle/ai/tile_score.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ranges>
#include <span>

namespace
{

constexpr int objectiveRadius = 5;
constexpr int middleRadius = 10;
constexpr int outerRadius = 15;
constexpr int threatCap = 50;
constexpr int unitWeight = 25;

} // namespace

/* Count visible occupied tiles, including a large vehicle's secondary tiles. The bonus
   saturates after the second tile. */
int threatInLineOfSight(const Battlefield & battlefield, int armyIndex, const uint8_t * threats)
{
    const std::span tiles{threats, static_cast<size_t>(battlefield.map.width) * battlefield.map.height};
    int count = 0;

    for (const Unit & other : battlefield.allUnits())
    {
        const Position position = other.position;

        if (!hostile(battlefield, armyIndex, other.armyIndex) || !other.isActive() || (position.y < 0))
        {
            continue;
        }

        if (binary::masked(storage::at(tiles, tileIndex(battlefield.map, position.x, position.y)), board::inLineOfSight) != 0)
        {
            count++;
        }

        forEachExtraTile(
            *other.unitType,
            position,
            [&](Position tile)
            {
                if ((mapTile(battlefield.map, tile.x, tile.y) != nullptr) &&
                    (binary::masked(storage::at(tiles, tileIndex(battlefield.map, tile.x, tile.y)), board::inLineOfSight) != 0))
                {
                    count++;
                }
            });

        if (count >= 2)
        {
            return threatCap;
        }
    }

    return unitWeight * count;
}

int spacingScore(const Battlefield & battlefield, const Unit & unit, Position position, uint32_t ignored)
{
    constexpr int neighbourRadius = 8;
    constexpr int nearbyBonus = 7;
    int score = 0;
    int nearby = 0;

    // Direct neighbours use up the same three places, so the order matters.
    for (const Unit & other : battlefield.allUnits() | std::views::reverse)
    {
        if ((&other == &unit) || (other.armyIndex != unit.armyIndex) || (other.position.y < 0) ||
            ((other.flags & ignored) != 0U))
        {
            continue;
        }

        const int distance = staggeredDistance(position, other.position);

        if (distance > neighbourRadius)
        {
            continue;
        }

        if (distance <= 1)
        {
            score -= tile_score::positionWeight;
        }
        else if (nearby < 3)
        {
            score += nearbyBonus;
        }

        nearby++;
    }

    return score;
}

int terrainScore(const Tile & tile)
{
    const int terrain = board::terrainKind(tile.terrain);
    const bool useful =
        (terrain == board::difficultTerrain) || (terrain == board::impassableToVehicles) || (terrain == board::buildingTerrain);
    return useful ? tile_score::terrainBonus : 0;
}

int objectiveScore(const Battlefield & battlefield, int armyIndex, Position position, OwnObjectives own)
{
    const Region & region = *battleRegion(battlefield);
    int score = 0;

    for (size_t i = 0; i < region.objectiveCount; i++)
    {
        const auto & objective = region.objectives.at(i);
        const int distance = staggeredDistance(
            position.x, position.y, static_cast<int32_t>(objective.front()), static_cast<int32_t>(objective.at(1)));
        const bool held = battlefield.objectiveOwner.at(i) == battlefield.armies.at(armyIndex).armyType - army_type::imperial;

        if (distance <= objectiveRadius)
        {
            score += tile_score::positionWeight;
        }

        if (held && (own == OwnObjectives::CountLess))
        {
            continue;
        }

        if (distance <= middleRadius)
        {
            score += tile_score::positionWeight;
        }

        if (distance <= outerRadius)
        {
            score += tile_score::positionWeight;
        }
    }

    return score;
}
