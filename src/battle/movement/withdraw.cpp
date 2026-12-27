#include "battle/movement/withdraw.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/movement/orders.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/step.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>

namespace
{

constexpr int exitHeight = 15;
constexpr int boundary = 68;
constexpr int northLimit = 5;
constexpr int lastRow = 73;
constexpr int attempts = 6;
constexpr int interiorLimit = 67;
constexpr int firstInteriorRow = 7;
constexpr unsigned retreating = unit_flag::retreating | unit_flag::withdrawing;
constexpr unsigned withdrawalMask = unit_flag::inactive | retreating;

bool exitTile(const Cell * cell)
{
    return (cell != nullptr) && ((cell->feature >> 4U) == exitHeight) &&
           (board::terrainKind(cell->terrain) == board::blockedTerrain);
}

} // namespace

/* Scan past the north boundary or up to the south one. */
Position boundaryCell(const Battlefield & battlefield, Position goal)
{
    goal.x = std::max(goal.x, 1);

    goal.x = std::min(goal.x, boundary);

    if (goal.y <= 1)
    {
        while ((goal.y < northLimit) && exitTile(mapCell(battlefield.map, goal.x, goal.y)))
        {
            goal.y++;
        }
    }
    else if (goal.y >= boundary)
    {
        while (const Cell * cell = mapCell(battlefield.map, goal.x, goal.y))
        {
            if (exitTile(cell) || ((goal.y >= lastRow) && (board::terrainKind(cell->terrain) == board::blockedTerrain)))
            {
                break;
            }

            goal.y++;
        }

        goal.y--;
    }

    return goal;
}

namespace
{

/* Each failed search shifts the wildcard axis in the same randomly
   chosen direction, even after the last of six attempts. */
Position exitGoal(Battlefield & battlefield, Dice dice, Unit & unit)
{
    const int step = (binary::parity(dice.roll("exit_goal:1")) != 0) ? 3 : -3;
    const Position edge = armyEdge(battlefield, unit.side);
    Position goal = edge;

    if (edge.x == board::wildcard)
    {
        goal.x = unit.position.x;
    }

    if (edge.y == board::wildcard)
    {
        goal.y = unit.position.y;
    }

    goal = boundaryCell(battlefield, goal);

    for (int n = 0; n < attempts; n++)
    {
        if (routeCost(battlefield, unit, goal.x, goal.y, false) != 0)
        {
            break;
        }

        if (edge.x == board::wildcard)
        {
            goal.x += step;
        }

        if (edge.y == board::wildcard)
        {
            goal.y += step;
        }

        goal = combat::clampToMap(battlefield.map, goal);
    }

    return goal;
}

bool atExit(const Map & map, Position position)
{
    if ((position.x > 2) && (position.x < interiorLimit) && (position.y >= firstInteriorRow) && (position.y < interiorLimit))
    {
        return false;
    }

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(position, d);

        if (exitTile(mapCell(map, tile.x, tile.y)))
        {
            return true;
        }
    }

    return false;
}

} // namespace

/* The phase timer waits for the active route and every remaining child before granting at
   most one more withdrawal. A withdrawal always animates, even while the AI's normal
   movement is hidden. */
void withdrawUnits(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (!battle->noSelection)
    {
        Unit & unit = battlefield.units.at(battlefield.selected);

        if (continueRotation(game, unit))
        {
            return;
        }

        /* A timed first-half wait can outlive the last movement point. Test the displayed action
           and keep its midpoint callback active across the player dialog. */
        if (unit.route.active && ((unit.movement != 0) || (unit.members.at(board::leader).wait == 0)))
        {
            return;
        }

        if (unit.isWalking())
        {
            return;
        }

        if (unit.route.active)
        {
            unit.route.count = 0;
            unit.route.goal = unit.position;

            /* Only a first-half idle poll still owes a midpoint update. By the second half it is
               already committed. */
            if (unit.secondHalf != 0)
            {
                unit.route.active = false;
                unit.arrived = true;
                unit.position.facing = board::standing(board::heading(unit.position.facing));
            }
            else
            {
                unit.route.finishing = battle->finishingStep = true;
            }
        }

        battle->noSelection = true;
        game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
        unit.movement = 0;

        if (atExit(battlefield.map, unit.position))
        {
            withdrawLoss(game, unit);
        }
    }

    for (int i = 0; i < battlefield.count; i++)
    {
        Unit & unit = battlefield.units.at(i);

        if ((unit.flags & withdrawalMask) != retreating)
        {
            continue;
        }

        unit.flags &= ~unit_flag::withdrawing;
        unit.movement = 2 * unit.unitType->speed;
        battlefield.selected = i;
        battle->noSelection = false;
        const Position goal = exitGoal(battlefield, Dice{game.rng}, unit);

        game.events(battle_event::RouteTraced{.site = "withdraw_actors:1", .unitIndex = i, .x = goal.x, .y = goal.y});

        startWithdrawal(game, unit, goal);
        return;
    }

    battlefield.actionMode = 0;
    battle->phase.handOver();
}
