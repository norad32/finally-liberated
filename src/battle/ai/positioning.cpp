#include "battle/ai/positioning.hpp"
#include "battle/ai/threat.hpp"
#include "battle/ai/tile_score.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/route_search.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/reader.hpp"
#include <cstdint>
#include <cstdlib>
#include <optional>

namespace
{

constexpr int pressureWeight = 10;
constexpr int initialDistance = 99;
constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::routed;
constexpr unsigned influenceMask = 127U;
constexpr int terrainMargin = 314;
constexpr int rejectedScore = 999;
constexpr int deploymentThreshold = 12;
constexpr int visibilityMargin = 150;
constexpr unsigned visibilityShift = 7U;
constexpr int initialScore = 9999;
constexpr int approachWeight = 25;

} // namespace

void pauseSearch(BattleGame & game)
{
    if (game.searchStep != nullptr)
    {
        game.searchStep(game);
    }
}

namespace
{

void objectiveGoal(Battlefield & battlefield, Unit & unit)
{
    const Region * region = battleRegion(battlefield);
    int best = initialDistance;
    bool contested = false;

    for (int i = static_cast<int>(region->objectiveCount) - 1; i >= 0; i--)
    {
        const Position goal = {
            .x = static_cast<int32_t>(region->objectives.at(i).front()),
            .y = static_cast<int32_t>(region->objectives.at(i).at(1)),
            .facing = 0,
        };
        const bool friendly =
            battlefield.objectiveOwner.at(i) == battlefield.armies.at(unit.armyIndex).armyType - army_type::imperial;

        if ((contested || friendly) && (staggeredDistance(unit.position, goal) >= best))
        {
            continue;
        }

        const int cost = routeCost(battlefield, unit, goal.x, goal.y, false);

        if ((cost == 0) || ((contested || friendly) && (cost - 1 >= best)))
        {
            continue;
        }

        best = cost - 1;
        contested |= !friendly;
        unit.route.goal = goal;
    }
}

/* The pruning thresholds precede the progress bonus. Adjacent allies consume one of the
   same three slots as the spacing bonus. */
int scoreTile(Battlefield & battlefield, const Unit & unit, Position position, int radius, int minimum, int threshold)
{
    const Map & map = battlefield.map;
    const int index = tileIndex(map, position.x, position.y);
    int score = -pressureWeight *
                abs(binary::masked(battlefield.search.influence.at(index), influenceMask) - battlefield.search.pressure);
    /* The incumbent score selects the search mode. Two friendly objectives can drive pressure
       to -100, so a movement scan can hit the deployment sentinel on the next candidate. */
    const bool deployment = threshold == -1000;

    if (deployment)
    {
        const Position edge = armyEdge(battlefield, unit.armyIndex);
        const int inward = 21 - abs((edge.x == 35 ? position.y : position.x) - 35);
        score = inward > 0 ? inward * tile_score::inwardWeight : 0;
    }

    score += terrainScore(map.tiles.at(index));

    if (score + terrainMargin < threshold)
    {
        return -rejectedScore;
    }

    score += spacingScore(battlefield, unit, position, outOfAction) +
             objectiveScore(battlefield, unit.armyIndex, position, OwnObjectives::CountLess);

    if (deployment && (score < deploymentThreshold))
    {
        return score;
    }

    if (score + visibilityMargin < threshold)
    {
        return -rejectedScore;
    }

    const int area = tileSight(map, position.x, position.y, radius, minimum, battlefield.search.influence.data());

    if (area != 0)
    {
        int visible = 0;

        for (int i = 0; i < map.width * map.height; i++)
        {
            visible += battlefield.search.influence.at(i) >> visibilityShift;
        }

        score += (board::percent * visible / area) +
                 threatInLineOfSight(battlefield, unit.armyIndex, battlefield.search.influence.data());
    }

    return score;
}

} // namespace

std::optional<Position> chooseTile(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;

    if (unit.target >= 0)
    {
        targetSight(battlefield.map, unit, battlefield.units.at(unit.target).position, battlefield.search.influence.data());
        seekCover(battlefield, unit);
    }
    else
    {
        objectiveGoal(battlefield, unit);
    }

    int radius{};
    int minimum{};
    weaponBounds(unit, &radius, &minimum);
    Position best = unit.position;
    const Position goal = unit.route.goal;
    const int remaining = staggeredDistance(best, goal);
    int high = scoreTile(battlefield, unit, best, radius, minimum, -initialScore);
    findRoute(battlefield, unit, best.x, best.y, true, false);

    for (int y = -map_limits::rowBias; y < battlefield.map.height - map_limits::rowBias; y++)
    {
        for (int x = 0; x < battlefield.map.width; x++)
        {
            const Position position = {.x = x, .y = y, .facing = 0};
            const int cost = battlefield.search.routeCosts.at(tileIndex(battlefield.map, position.x, position.y));

            if ((cost <= 1) || (cost > unit.movementPoints + 1))
            {
                continue;
            }

            pauseSearch(game);
            int score = scoreTile(battlefield, unit, position, radius, minimum, high);

            if (remaining != 0)
            {
                score += (remaining - staggeredDistance(position, goal)) * approachWeight;
            }

            if (score > high)
            {
                best = position;
                high = score;
            }
        }
    }

    return high == -1 ? std::nullopt : std::optional{best};
}
