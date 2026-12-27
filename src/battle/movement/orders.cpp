#include "battle/movement/orders.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/step.hpp"
#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include <cstring>

void chargeTarget(BattleGame * game, Unit * attacker, const Unit * target)
{
    MatchState * session = &game->session;
    attacker->target = session->unitIndex(target);
    // The unit keeps its own tile as its goal until it finds a way to the target.
    // The last path is part of the save, so it stays until a new one is found.
    const auto runs = attacker->route.runs;
    attacker->route = Route{.goal = attacker->position, .charging = true};
    attacker->route.runs = runs;
    game->events(battle_event::ChargeOrdered{.unitIndex = session->unitIndex(attacker)});
    attacker->position.facing = board::withHeading(board::charging, board::heading(attacker->position.facing));
    session->action_mode = 1;
    session->moveInFormation = false;
    session->battle->phase.move();

    if (session->turn == session->owner)
    {
        routes::reachedContact(game, attacker);
    }
}

namespace
{

bool canAffordStep(const MatchState & session, const Unit & unit)
{
    if (unit.route.count == 0)
    {
        return true;
    }

    const int direction = unit.route.runs.front().direction;
    const int cost = stepCost(&session, &unit, unit.position.x, unit.position.y, direction, true);
    return (cost <= unit.movement) || (cost >= route_flag::blocked);
}

void leaveHalfTurned(Unit & unit, int heading)
{
    const int goal = board::heading(unit.position.facing);
    unit.position.facing = board::withHeading(board::advancing, goal);

    if (((unit.flags & unit_flag::squad) != 0U) && (goal != heading))
    {
        unit.route.heading = heading;
        unit.route.turning = true;
    }
}

} // namespace

bool aiMove(BattleGame * game, Unit * unit, int x, int y)
{
    MatchState * session = &game->session;

    game->events(battle_event::RouteTraced{.site = "rank_move:1", .unitIndex = session->unitIndex(unit), .x = x, .y = y});

    unit->route = Route{.goal = {.x = x, .y = y, .facing = 0}};
    unit->stripped = true;

    if (routes::search(session, unit, x, y, false, Occupancy::Penalize) == 0)
    {
        routes::stop(game, unit);
        return false;
    }

    encodeRoute(session, unit, false);
    session->action_mode = 1;
    const int heading = board::heading(unit->position.facing);
    const bool affordable = canAffordStep(*session, *unit);

    /* Keep the destination even if movement must wait for the gunner's recoil to finish. */
    if (unit->recoil == 0)
    {
        routes::followAi(game, unit);
    }

    // The search can underrate the first step. The order then ends at once, with the unit only
    // half turned.
    if (!affordable && (unit->recoil == 0))
    {
        leaveHalfTurned(*unit, heading);
        return true;
    }

    /* Reselect the mover only after routing. A lingering blast can clear the selection during
       the tile scan, and synchronous Snap Fire can take over the phase on arrival. */
    if (session->battle->phase.idle())
    {
        session->selected = session->unitIndex(unit);
        session->battle->no_selection = false;
        session->battle->phase.move();
    }

    return true;
}

void startWithdrawal(BattleGame * game, Unit * unit, Position goal)
{
    unit->route = Route{.goal = goal};
    unit->stripped = true;

    if (findRoute(&game->session, unit, goal.x, goal.y, false, false) > 1)
    {
        routes::beginStep(game, unit);
    }
    else
    {
        routes::stop(game, unit);
    }
}

namespace
{

void orderUnit(BattleGame * game, const Unit * lead, Unit * f, bool & failedSearch)
{
    MatchState * session = &game->session;

    if (((f->flags & unit_flag::inactive) != 0U) ||
        ((f != lead) && (!session->moveInFormation || !routes::sameDetachment(f, lead))))
    {
        return;
    }

    const Position goal = f->route.goal;

    game->events(battle_event::RouteTraced{
        .site = session->moveInFormation ? "route_group:1" : "battle_input:1",
        .unitIndex = session->unitIndex(f),
        .x = goal.x,
        .y = goal.y,
    });

    /* A route search restores just the occupant bits at its origin.
       The next formation search re-marks the other moving units. */
    for (int j = 0; session->moveInFormation && (j < session->count); j++)
    {
        if (routes::sameDetachment(f, &session->units.at(j)) && ((session->units.at(j).flags & unit_flag::inTransit) != 0U))
        {
            session->units.at(j).stripped = false;
        }
    }

    f->stripped = true;
    memset(f->route.runs.data(), 0, sizeof f->route.runs);

    if (findRoute(session, f, goal.x, goal.y, false, true) <= 1)
    {
        f->route.goal = f->position;

        if (f == lead)
        {
            failedSearch = true;
        }

        return;
    }

    const Undo prior = {
        .position = f->position,
        .movement = f->movement,
        .uses = f->uses,
        .flags = f->flags,
        .valid = true,
    };

    if (routes::beginStep(game, f))
    {
        game->events(battle_event::FirstStepTaken{.unitIndex = session->unitIndex(f), .leading = f == lead});
        f->undo = prior;
        session->battle->phase.move();
    }
}

} // namespace

DigInResult digIn(const BattleGame & game, Unit & unit)
{
    if ((squadSize(unit.unitType) != board::squadMembers) || (unit.movement < unit.unitType->speed))
    {
        return DigInResult::Refused;
    }

    if (!canDigIn(&game.session.map, unit.position.x, unit.position.y))
    {
        return DigInResult::WrongGround;
    }

    unit.digging = true;
    unit.movement = unit.uses = 0;
    game.events(battle_event::DigInStarted{.unitIndex = game.session.unitIndex(&unit)});
    return DigInResult::Started;
}

bool issueOrder(BattleGame * game, int x, int y)
{
    MatchState * session = &game->session;
    Unit * lead = &session->units.at(session->selected);
    const int dx = x - lead->position.x;
    const int dy = y - lead->position.y;

    if (!session->battle->phase.idle() || (lead->movement == 0) || lead->dugIn || (mapCell(&session->map, x, y) == nullptr))
    {
        return false;
    }

    const int direction = lead->route.turning ? lead->route.heading : board::heading(lead->position.facing);
    game->events(battle_event::MovePlanned{.unitIndex = session->selected});
    bool failedSearch = false;
    lead->route.goal = Position{.x = x, .y = y, .facing = lead->position.facing};

    for (int i = 0; session->moveInFormation && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit == lead) || !routes::sameDetachment(unit, lead) || ((unit->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        Position goal = {.x = unit->position.x + dx, .y = unit->position.y + dy, .facing = unit->position.facing};

        if ((routes::search(session, unit, goal.x, goal.y, false, Occupancy::Project) == 0) &&
            !routes::backtrack(session, unit, &goal))
        {
            goal = lead->route.goal;

            if (!routes::backtrack(session, unit, &goal))
            {
                continue;
            }
        }

        unit->route.goal = goal;
    }

    for (int i = 0; i < session->count; i++)
    {
        orderUnit(game, lead, &session->units.at(i), failedSearch);
    }

    /* A failed search returns zero, unlike a spent route (-1). The next phase poll reattaches
       the marker even though no movement or undo slot was committed. */
    if (!session->battle->phase.idle())
    {
        session->action_mode = 1;
    }
    else if (failedSearch)
    {
        session->battle->phase.move();
    }

    if (!session->battle->phase.idle())
    {
        game->events(
            battle_event::MoveOrdered{.direction = session->moveInFormation ? board::heading(unitFrame(lead)) : direction});

        /* The viewport may pan immediately, before the turning SET
           installs its first channel. Keep the previous air pose until then. */
        if ((lead->flags & unit_flag::aircraft) != 0U)
        {
            session->battle->turn_pending = true;
        }
    }

    return !session->battle->phase.idle();
}

/* The logical height changes immediately. Both channels retain the original height until
   the first SET step. */
bool adjustFlight(BattleGame * game, Unit * unit, int change)
{
    MatchState * session = &game->session;
    const Cell * cell = mapCell(&session->map, unit->position.x, unit->position.y);
    const int goal = unit->altitude + change;

    if (((unit->flags & unit_flag::aircraft) == 0U) || (cell == nullptr) || (change == 0) ||
        ((change % board::elevationStep) != 0) || (goal >= board::cruiseAltitude) ||
        ((change < 0) && (goal <= binary::masked(cell->feature, board::heightMask))))
    {
        return false;
    }

    unit->flight_start = unit->altitude;
    unit->flight_floor = binary::masked(cell->feature, board::heightMask);

    unit->flight_delta = change;
    unit->flight_delay = 0;
    unit->altitude = goal;
    game->events(battle_event::AltitudeChanged{.unitIndex = session->unitIndex(unit), .change = change});
    session->battle->phase.move();
    return true;
}

void undoOrder(BattleGame * game)
{
    MatchState * session = &game->session;
    const Unit * lead = &session->units.at(session->selected);

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (!unit->undo.valid || ((unit != lead) && (!session->moveInFormation || !routes::sameDetachment(unit, lead))))
        {
            continue;
        }

        const Position old = unit->position;
        unit->position = unit->undo.position;
        unit->movement = unit->undo.movement;
        unit->uses = unit->undo.uses;
        unit->flags = unit->undo.flags;
        unit->undo.valid = false;
        routes::stop(game, unit);
        unit->route.finishing = false;

        for (Member & member : unit->members)
        {
            member.walking = false;
        }

        scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});

        game->events(battle_event::MoveUndone{.unitIndex = i, .from = old});

        unit->arrived = unit->reserved = unit->stripped = false;
    }

    game->events(battle_event::OrdersChanged{});
    game->events(battle_event::RangeRefreshed{.changed = updateRange(session)});
}
