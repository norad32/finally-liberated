#include "battle/sound.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <utility>

namespace withdraw_rules
{

constexpr int exitHeight = 15;
constexpr int exitTerrain = 5;
constexpr int boundary = 68;
constexpr int northLimit = 5;
constexpr int lastRow = 73;
constexpr int attempts = 6;
constexpr int interiorLimit = 67;
constexpr int firstInteriorRow = 7;
constexpr unsigned withdrawalMask = 0x300090U;
constexpr int retreating = 0x90;
constexpr unsigned withdrawOrder = 0x80U;

} // namespace withdraw_rules

namespace
{

bool exitTile(const Cell * cell)
{
    return (cell != nullptr) && ((cell->feature >> 4U) == withdraw_rules::exitHeight) &&
           (board::terrainKind(cell->terrain) == withdraw_rules::exitTerrain);
}

} // namespace

/* Scan past the north boundary or up to the south one. */
Position boundaryCell(const Session * session, Position goal)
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
                ((goal.y >= withdraw_rules::lastRow) && (board::terrainKind(cell->terrain) == withdraw_rules::exitTerrain)))
            {
                break;
            }

            goal.y++;
        }

        goal.y--;
    }

    return goal;
}

/* Each failed search shifts the wildcard axis in the same randomly
   chosen direction, even after the last of six attempts. */
namespace
{

Position exitGoal(Game * game, Unit * unit)
{
    Session * session = &game->session;
    const int step = (binary::parity(battleDrawAt(&game->rng, "exit_goal:1")) != 0) ? 3 : -3;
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
        const Cell * cell = mapCell(map, position.x + step_x.at(d), position.y + step_y.at(binary::parity(position.x)).at(d));

        if (exitTile(cell))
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
void withdrawUnits(Game * game)
{
    Session * session = &game->session;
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
            if (unit->members.at(i).walking)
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
        battle_sound::stopMotion(*game, *unit);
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

        f->flags &= ~withdraw_rules::withdrawOrder;
        f->movement = 2 * f->unitType->speed;
        session->selected = i;
        battle->no_selection = false;
        const Position goal = exitGoal(game, f);

        if (game->observeRoute != nullptr)
        {
            game->observeRoute("withdraw_actors:1", std::to_underlying(f->id), goal.x, goal.y);
        }

        startWithdrawal(game, f, goal);
        return;
    }

    session->action_mode = 0;
    battle->pending = field_action::handover;
}
