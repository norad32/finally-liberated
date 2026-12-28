#include "battle/movement/orders.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/step.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/contact.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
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

    if ((battlefield.turn == battlefield.viewer) && inContact(attacker, target))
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

    if (battlefield.moveInFormation)
    {
        remarkDetachment(battlefield, unit);
    }

    unit.stripped = true;
    memset(unit.route.runs.data(), 0, sizeof unit.route.runs);

    if (findRoute(battlefield, unit, goal.x, goal.y, false, true) <= 1)
    {
        unit.route.goal = unit.position;
        unit.route.resume = false;

        if (&unit == &lead)
        {
            failedSearch = true;
        }

        return;
    }

    // Undo takes back every order since the unit was selected.
    const Undo prior = unit.undo.valid ? unit.undo : unit.undoPoint();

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
    if ((squadSize(*unit.unitType) != board::squadMembers) || unit.dugIn)
    {
        return DigInResult::Refused;
    }

    if (!canDigIn(game.battlefield.map, unit.position.x, unit.position.y))
    {
        return DigInResult::WrongGround;
    }

    if (unit.movement < unit.unitType->speed)
    {
        return DigInResult::TooTired;
    }

    unit.digging = true;
    unit.movement = unit.uses = 0;
    game.events(battle_event::DigInStarted{.unitIndex = game.battlefield.unitIndex(unit)});
    return DigInResult::Started;
}

bool leaveCover(const BattleGame & game, Unit & unit)
{
    if (!unit.dugIn)
    {
        return false;
    }

    unit.dugIn = false;
    game.events(battle_event::CoverLeft{.unitIndex = game.battlefield.unitIndex(unit)});
    return true;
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
    lead.route.resume = true;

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
        unit.route.resume = true; // Those that start before it can wait for it.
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
        const bool turned = battlefield.moveInFormation && !lead.route.rotating;
        game.events(battle_event::MoveOrdered{.direction = turned ? board::heading(unitFrame(lead)) : direction});

        /* The viewport may pan immediately, before the turning SET
           installs its first channel. Keep the previous air pose until then. */
        if (lead.isAircraft())
        {
            battlefield.battle->rotationPending = true;
        }
    }

    return !battlefield.battle->phase.idle();
}

namespace
{

// Both would go back to the same tile, for example because one of them found an enemy there.
bool goesFirst(const Unit & unit, const Unit & other, const Unit & lead)
{
    const bool there = sameTile(unit.position, unit.undo.position);

    if (there != sameTile(other.position, unit.undo.position))
    {
        return there;
    }

    return (&unit == &lead) || ((&other != &lead) && (&unit < &other));
}

// Aircraft share their tile with units on the ground.
bool isBlocked(const Battlefield & battlefield, const Unit & unit, const Unit & lead)
{
    const auto blocks = [&](const Unit & other)
    {
        if ((&other == &unit) || !other.isActive() || other.isAircraft())
        {
            return false;
        }

        if (!other.undo.valid)
        {
            return sameTile(other.position, unit.undo.position);
        }

        return sameTile(other.undo.position, unit.undo.position) && !goesFirst(unit, other, lead);
    };

    return !unit.isAircraft() && std::ranges::any_of(battlefield.allUnits(), blocks);
}

// A unit stays where it is if its old tile is taken. That can keep others from going back as well.
void keepBlockedUnits(Battlefield & battlefield, const Unit & lead)
{
    const auto units = battlefield.allUnits();
    const auto findBlocked = [&]
    {
        return std::ranges::find_if(units,
                                    [&](const Unit & unit) { return unit.undo.valid && isBlocked(battlefield, unit, lead); });
    };

    for (auto blocked = findBlocked(); blocked != units.end(); blocked = findBlocked())
    {
        blocked->undo.valid = false;
    }
}

} // namespace

void undoOrder(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    const Unit & lead = battlefield.units.at(battlefield.selected);
    keepBlockedUnits(battlefield, lead);

    // The others can only have moved in formation with this one.
    for (int i = 0; i < battlefield.count; i++)
    {
        Unit & unit = battlefield.units.at(i);

        if (!unit.undo.valid || !sameDetachment(unit, lead))
        {
            continue;
        }

        const Position old = unit.position;
        unit.position = unit.undo.position;

        if (unit.altitude != unit.undo.altitude)
        {
            unit.altitude = unit.undo.altitude;
            unit.flightFloor = unit.undo.flightFloor;
            unit.flightDelta = unit.flightDelay = 0;
        }

        unit.movement = unit.undo.movement;
        unit.uses = unit.undo.uses;
        unit.flags = unit.undo.flags;
        unit.dugIn = unit.undo.dugIn;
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
