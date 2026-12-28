#include "battle/turn/air_support.hpp"
#include "battle/board/travel_cost.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <cstdlib>

namespace
{

constexpr int retryLimit = 150;
constexpr int positionTrials = 152;
constexpr int edgeTrials = 36;

void widenApproach(const Position & edge, Position & position, int & attempts)
{
    if (attempts > retryLimit)
    {
        if (edge.x == board::wildcard)
        {
            position.y += position.y < board::wildcard ? 1 : -1;
        }
        else
        {
            position.x += position.x < board::wildcard ? 1 : -1;
        }

        attempts = 0;
    }
}

} // namespace

namespace air_support
{

/* Entry is randomized along the deployment edge, but the initial flight bearing always
   follows player zero's army type. */
Unit * launchFlyer(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.armyIndex != battlefield.currentPlayer) || unit.detached ||
            ((unit.unitType->flags & unit_type_flag::strikeCraft) == 0U) || !unit.isDestroyed() ||
            ((unit.flags & unit_flag::done) != 0U) || (unit.shotsRemaining == 0) ||
            ((battlefield.armies.at(unit.armyIndex).detachmentFlags.at(unit.detachment) & detachment_flag::done) != 0U))
        {
            continue;
        }

        const Position edge = armyEdge(battlefield, unit.armyIndex);
        Position position = boundaryTile(battlefield, edge);
        int attempts = 0;

        for (int trial = 0; trial < positionTrials * edgeTrials; trial++)
        {
            const char * site = edge.x == board::wildcard ? "launch_aircraft:1" : "launch_aircraft:2";
            const int axis = 10 + (Dice{game.random}.roll(site) % 50);

            if (edge.x == board::wildcard)
            {
                position.x = axis;
            }
            else
            {
                position.y = axis;
            }

            if (placementCost(battlefield, unit, position.x, position.y, true) < route_flag::blocked)
            {
                position.facing = board::standing(hostile(battlefield, unit.armyIndex, 0) ? board::west : 2);
                unit.flags &= ~unit_flag::destroyed;
                unit.position = position;
                unit.route = Route{.goal = position};
                unit.recallFrame = 0;
                game.events(battle_event::FlyerLaunched{.unitIndex = battlefield.unitIndex(unit)});
                unit.altitude = board::cruiseAltitude;
                updateLinesOfSight(battlefield, unit);
                return &unit;
            }

            widenApproach(edge, position, attempts);

            attempts++;
        }

        break;
    }

    return nullptr;
}

/* The return pose and the logical facing are independent. */
void recall(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Unit * unit = battlefield.battle->airStrikeUnit;

    if (unit == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        unit->flags |= unit_flag::done | unit_flag::destroyed;
        unit->recallFrame = board::standing(hostile(battlefield, unit->armyIndex, 0) ? 2 : board::west);
        constexpr int eastEdge = 2'240;
        const int x = unit->position.x * board::tilePixels;
        const int edge = board::facing(unit->recallFrame) == board::west ? 0 : eastEdge;
        const int distance = abs(x - edge);
        game.events(battle_event::FlyerRecalled{
            .unitIndex = battlefield.unitIndex(*unit),
            .x = x,
            .ground = groundY(battlefield.map, unit->position),
            .distance = distance,
        });
        unit->position.x = 0;
        unit->position.y = -2;
        unit->route = Route{.goal = unit->position};
    }

    battlefield.battle->airStrikeUnit = nullptr;
}

} // namespace air_support
