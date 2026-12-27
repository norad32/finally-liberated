#include "battle/movement/orders.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/step.hpp"
#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include <cstring>

void chargeTarget(BattleGame & game, Unit & attacker, const Unit & target)
{
    Battlefield & battlefield = game.battlefield;
    attacker.target = battlefield.unitIndex(target);
    // The unit keeps its own tile as its goal until it finds a way to the target.
    // The last path is part of the save, so it stays until a new one is found.
    const auto runs = attacker.route.runs;
    attacker.route = Route{.goal = attacker.position, .charging = true};
    attacker.route.runs = runs;
    game.events(battle_event::ChargeOrdered{.unitIndex = battlefield.unitIndex(attacker)});
    attacker.position.facing = board::withHeading(board::charging, board::heading(attacker.position.facing));
    battlefield.actionMode = 1;
    battlefield.moveInFormation = false;
    battlefield.battle->phase.move();

    if (battlefield.turn == battlefield.viewer)
    {
        routes::reachedContact(game, attacker);
    }
}

namespace
{

bool canAffordStep(const Battlefield & battlefield, const Unit & unit)
{
    if (unit.route.count == 0)
    {
        return true;
    }

    const int direction = unit.route.runs.front().direction;
    const int cost = stepCost(battlefield, unit, unit.position.x, unit.position.y, direction, true);
    return (cost <= unit.movement) || (cost >= route_flag::blocked);
}

void leaveHalfTurned(Unit & unit, int heading)
{
    const int goal = board::heading(unit.position.facing);
    unit.position.facing = board::withHeading(board::advancing, goal);

    if (unit.isSquad() && (goal != heading))
    {
        unit.route.heading = heading;
        unit.route.rotating = true;
    }
}

} // namespace

bool aiMove(BattleGame & game, Unit & unit, int x, int y)
{
    Battlefield & battlefield = game.battlefield;

    game.events(battle_event::RouteTraced{.site = "rank_move:1", .unitIndex = battlefield.unitIndex(unit), .x = x, .y = y});

    unit.route = Route{.goal = {.x = x, .y = y, .facing = 0}};
    unit.stripped = true;

    if (routes::search(battlefield, unit, x, y, false, Occupancy::Penalize) == 0)
    {
        routes::stop(game, unit);
        return false;
    }

    encodeRoute(battlefield, unit, false);
    battlefield.actionMode = 1;
    const int heading = board::heading(unit.position.facing);
    const bool affordable = canAffordStep(battlefield, unit);

    /* Keep the destination even if movement must wait for the gunner's recoil to finish. */
    if (unit.recoil == 0)
    {
        routes::followAi(game, unit);
    }

    // The search can underrate the first step. The order then ends at once, with the unit only
    // half turned.
    if (!affordable && (unit.recoil == 0))
    {
        leaveHalfTurned(unit, heading);
        return true;
    }

    /* Reselect the mover only after routing. A lingering blast can clear the selection during
       the tile scan, and synchronous Snap Fire can take over the phase on arrival. */
    if (battlefield.battle->phase.idle())
    {
        battlefield.selected = battlefield.unitIndex(unit);
        battlefield.battle->noSelection = false;
        battlefield.battle->phase.move();
    }

    return true;
}

void startWithdrawal(BattleGame & game, Unit & unit, Position goal)
{
    unit.route = Route{.goal = goal};
    unit.stripped = true;

    if (findRoute(game.battlefield, unit, goal.x, goal.y, false, false) > 1)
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

void orderUnit(BattleGame & game, const Unit & lead, Unit & unit, bool & failedSearch)
{
    Battlefield & battlefield = game.battlefield;

    if (!unit.isActive() || ((&unit != &lead) && (!battlefield.moveInFormation || !sameDetachment(unit, lead))))
    {
        return;
    }

    const Position goal = unit.route.goal;

    game.events(battle_event::RouteTraced{
        .site = battlefield.moveInFormation ? "route_group:1" : "battle_input:1",
        .unitIndex = battlefield.unitIndex(unit),
        .x = goal.x,
        .y = goal.y,
    });

    /* A route search restores just the occupant bits at its origin.
       The next formation search re-marks the other moving units. */
    for (int j = 0; battlefield.moveInFormation && (j < battlefield.count); j++)
    {
        if (sameDetachment(unit, battlefield.units.at(j)) && ((battlefield.units.at(j).flags & unit_flag::inTransit) != 0U))
        {
            battlefield.units.at(j).stripped = false;
        }
    }

    unit.stripped = true;
    memset(unit.route.runs.data(), 0, sizeof unit.route.runs);

    if (findRoute(battlefield, unit, goal.x, goal.y, false, true) <= 1)
    {
        unit.route.goal = unit.position;

        if (&unit == &lead)
        {
            failedSearch = true;
        }

        return;
    }

    const Undo prior = {
        .position = unit.position,
        .movement = unit.movement,
        .uses = unit.uses,
        .flags = unit.flags,
        .valid = true,
    };

    if (routes::beginStep(game, unit))
    {
        game.events(battle_event::FirstStepTaken{.unitIndex = battlefield.unitIndex(unit), .leading = &unit == &lead});
        unit.undo = prior;
        battlefield.battle->phase.move();
    }
}

} // namespace

DigInResult digIn(const BattleGame & game, Unit & unit)
{
    if ((squadSize(*unit.unitType) != board::squadMembers) || (unit.movement < unit.unitType->speed))
    {
        return DigInResult::Refused;
    }

    if (!canDigIn(game.battlefield.map, unit.position.x, unit.position.y))
    {
        return DigInResult::WrongGround;
    }

    unit.digging = true;
    unit.movement = unit.uses = 0;
    game.events(battle_event::DigInStarted{.unitIndex = game.battlefield.unitIndex(unit)});
    return DigInResult::Started;
}

bool issueOrder(BattleGame & game, int x, int y)
{
    Battlefield & battlefield = game.battlefield;
    Unit & lead = battlefield.units.at(battlefield.selected);
    const int dx = x - lead.position.x;
    const int dy = y - lead.position.y;

    if (!battlefield.battle->phase.idle() || (lead.movement == 0) || lead.dugIn || (mapCell(battlefield.map, x, y) == nullptr))
    {
        return false;
    }

    const int direction = lead.route.rotating ? lead.route.heading : board::heading(lead.position.facing);
    game.events(battle_event::MovePlanned{.unitIndex = battlefield.selected});
    bool failedSearch = false;
    lead.route.goal = Position{.x = x, .y = y, .facing = lead.position.facing};

    for (int i = 0; battlefield.moveInFormation && (i < battlefield.count); i++)
    {
        Unit & unit = battlefield.units.at(i);

        if ((&unit == &lead) || !sameDetachment(unit, lead) || !unit.isActive())
        {
            continue;
        }

        Position goal = {.x = unit.position.x + dx, .y = unit.position.y + dy, .facing = unit.position.facing};

        if ((routes::search(battlefield, unit, goal.x, goal.y, false, Occupancy::Project) == 0) &&
            !routes::backtrack(battlefield, unit, &goal))
        {
            goal = lead.route.goal;

            if (!routes::backtrack(battlefield, unit, &goal))
            {
                continue;
            }
        }

        unit.route.goal = goal;
    }

    for (int i = 0; i < battlefield.count; i++)
    {
        orderUnit(game, lead, battlefield.units.at(i), failedSearch);
    }

    /* A failed search returns zero, unlike a spent route (-1). The next phase poll reattaches
       the marker even though no movement or undo slot was committed. */
    if (!battlefield.battle->phase.idle())
    {
        battlefield.actionMode = 1;
    }
    else if (failedSearch)
    {
        battlefield.battle->phase.move();
    }

    if (!battlefield.battle->phase.idle())
    {
        game.events(
            battle_event::MoveOrdered{.direction = battlefield.moveInFormation ? board::heading(unitFrame(lead)) : direction});

        /* The viewport may pan immediately, before the turning SET
           installs its first channel. Keep the previous air pose until then. */
        if (lead.isAircraft())
        {
            battlefield.battle->rotationPending = true;
        }
    }

    return !battlefield.battle->phase.idle();
}

/* The logical height changes immediately. Both channels retain the original height until
   the first SET step. */
bool adjustFlight(BattleGame & game, Unit & unit, int change)
{
    Battlefield & battlefield = game.battlefield;
    const Cell * cell = mapCell(battlefield.map, unit.position.x, unit.position.y);
    const int goal = unit.altitude + change;

    if (!unit.isAircraft() || (cell == nullptr) || (change == 0) || ((change % board::elevationStep) != 0) ||
        (goal >= board::cruiseAltitude) || ((change < 0) && (goal <= binary::masked(cell->feature, board::heightMask))))
    {
        return false;
    }

    unit.flightStart = unit.altitude;
    unit.flightFloor = binary::masked(cell->feature, board::heightMask);

    unit.flightDelta = change;
    unit.flightDelay = 0;
    unit.altitude = goal;
    game.events(battle_event::AltitudeChanged{.unitIndex = battlefield.unitIndex(unit), .change = change});
    battlefield.battle->phase.move();
    return true;
}

void undoOrder(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    const Unit & lead = battlefield.units.at(battlefield.selected);

    for (int i = 0; i < battlefield.count; i++)
    {
        Unit & unit = battlefield.units.at(i);

        if (!unit.undo.valid || ((&unit != &lead) && (!battlefield.moveInFormation || !sameDetachment(unit, lead))))
        {
            continue;
        }

        const Position old = unit.position;
        unit.position = unit.undo.position;
        unit.movement = unit.undo.movement;
        unit.uses = unit.undo.uses;
        unit.flags = unit.undo.flags;
        unit.undo.valid = false;
        routes::stop(game, unit);
        unit.route.finishing = false;

        for (Member & member : unit.members)
        {
            member.walking = false;
        }

        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});

        game.events(battle_event::MoveUndone{.unitIndex = i, .from = old});

        unit.arrived = unit.reserved = unit.stripped = false;
    }

    game.events(battle_event::OrdersChanged{});
    game.events(battle_event::RangeRefreshed{.changed = updateRange(battlefield)});
}
