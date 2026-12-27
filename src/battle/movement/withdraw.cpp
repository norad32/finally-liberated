#include "battle/movement/withdraw.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/movement/orders.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/step.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>

namespace withdraw_rules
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

} // namespace withdraw_rules

namespace
{

bool exitTile(const Cell * cell)
{
    return (cell != nullptr) && ((cell->feature >> 4U) == withdraw_rules::exitHeight) &&
           (board::terrainKind(cell->terrain) == board::blockedTerrain);
}

} // namespace

/* Scan past the north boundary or up to the south one. */
Position boundaryCell(const MatchState * session, Position goal)
{
    goal.x = std::max(goal.x, 1);

    goal.x = std::min(goal.x, withdraw_rules::boundary);

    if (goal.y <= 1)
    {
        while ((goal.y < withdraw_rules::northLimit) && exitTile(mapCell(&session->map, goal.x, goal.y)))
        {
            goal.y++;
        }
    }
    else if (goal.y >= withdraw_rules::boundary)
    {
        while (const Cell * cell = mapCell(&session->map, goal.x, goal.y))
        {
            if (exitTile(cell) ||
                ((goal.y >= withdraw_rules::lastRow) && (board::terrainKind(cell->terrain) == board::blockedTerrain)))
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
Position exitGoal(MatchState * session, Dice dice, Unit * unit)
{
    const int step = (binary::parity(dice.roll("exit_goal:1")) != 0) ? 3 : -3;
    const Position edge = playerEdge(session, unit->side);
    Position goal = edge;

    if (edge.x == board::wildcard)
    {
        goal.x = unit->position.x;
    }

    if (edge.y == board::wildcard)
    {
        goal.y = unit->position.y;
    }

    goal = boundaryCell(session, goal);

    for (int n = 0; n < withdraw_rules::attempts; n++)
    {
        if (routeCost(session, unit, goal.x, goal.y, false) != 0)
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

        goal.x = std::max(goal.x, 0);

        if (goal.x >= session->map.width)
        {
            goal.x = session->map.width - 1;
        }

        goal.y = std::max(goal.y, -map_limits::rowBias);

        if (goal.y >= session->map.height - map_limits::rowBias)
        {
            goal.y = session->map.height - map_limits::rowBias - 1;
        }
    }

    return goal;
}

bool atExit(const Map * map, Position position)
{
    if ((position.x > 2) && (position.x < withdraw_rules::interiorLimit) && (position.y >= withdraw_rules::firstInteriorRow) &&
        (position.y < withdraw_rules::interiorLimit))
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
void withdrawUnits(BattleGame * game)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();

    if (!battle->no_selection)
    {
        Unit * unit = &session->units.at(session->selected);

        if (continueTurn(game, unit))
        {
            return;
        }

        /* A timed first-half wait can outlive the last movement point. Test the displayed action
           and keep its midpoint callback active across the player dialog. */
        if (unit->route.active && ((unit->movement != 0) || (unit->members.at(4).wait == 0)))
        {
            return;
        }

        for (int i = 0; i < board::squadMembers; i++)
        {
            if (unit->isWalking(i))
            {
                return;
            }
        }

        if (unit->route.active)
        {
            unit->route.count = 0;
            unit->route.goal = unit->position;

            /* Only a first-half idle poll still owes a midpoint update. By the second half it is
               already committed. */
            if (unit->second_half != 0)
            {
                unit->route.active = false;
                unit->arrived = true;
                unit->position.facing = board::standing(board::heading(unit->position.facing));
            }
            else
            {
                unit->route.finishing = battle->finishing_step = true;
            }
        }

        battle->no_selection = true;
        game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
        unit->movement = 0;

        if (atExit(&session->map, unit->position))
        {
            withdrawLoss(game, unit);
        }
    }

    for (int i = 0; i < session->count; i++)
    {
        Unit * f = &session->units.at(i);

        if ((f->flags & withdraw_rules::withdrawalMask) != withdraw_rules::retreating)
        {
            continue;
        }

        f->flags &= ~unit_flag::withdrawing;
        f->movement = 2 * f->unitType->speed;
        session->selected = i;
        battle->no_selection = false;
        const Position goal = exitGoal(session, Dice{game->rng}, f);

        game->events(battle_event::RouteTraced{.site = "withdraw_actors:1", .unitIndex = i, .x = goal.x, .y = goal.y});

        startWithdrawal(game, f, goal);
        return;
    }

    session->action_mode = 0;
    battle->phase.handOver();
}
