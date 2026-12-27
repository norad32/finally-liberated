#include "battle/movement/step.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/rotation.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/movement/altitude.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/weapons/firing.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/contact.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <cstring>
#include <span>

namespace
{

constexpr int halfStep = 8;
constexpr int flightClearance = 32;

} // namespace

bool routes::isWatched(const BattleGame & game, const Unit & unit)
{
    return (game.options.watch_ai != 0) && hasLineOfSight(game.battlefield.viewer, unit);
}

void routes::stop(const BattleGame & game, Unit & unit)
{
    game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    unit.position.facing = board::standing(board::heading(unit.position.facing));
    unit.flags &= ~(unit_flag::inTransit | unit_flag::waiting);

    if ((unit.flags & unit_flag::retreating) == 0U)
    {
        unit.flags &= ~unit_flag::acted;
    }

    unit.route.active = false;
    unit.route.charging = false;
    unit.route.rotating = false;
    unit.route.count = 0;
    unit.route.goal = unit.position;
}

/* The departure and arrival halves use their own tile's slope. A level crossing can still
   pass over a half-level lip. */
int routes::stepBank(const Map & map, Position from, Position position, bool second)
{
    const Cell * fromCell = mapCell(map, from.x, from.y);
    const Cell * toCell = mapCell(map, position.x, position.y);
    const Cell * here = second ? toCell : fromCell;
    const int shape = here->flags >> 7U;
    const int opposite = (second ? fromCell : toCell)->flags >> 7U;

    if ((binary::masked(here->feature, 4U) == 0) && (shape > 0) && (shape < board::firstFlatTile) &&
        (map.sets.at(binary::masked(here->flags, board::setMask)).kind != 0))
    {
        int rise = binary::masked(toCell->flags, board::elevationMask) - binary::masked(fromCell->flags, board::elevationMask);

        if ((rise == 0) && ((opposite == 0) || (opposite >= board::firstFlatTile)))
        {
            rise = second ? 1 : -1;
        }

        if (rise > 0)
        {
            return 1;
        }

        return rise < 0 ? 2 : 0;
    }

    return 0;
}

void routes::driveHalf(const Map & map, Unit & unit, Position from, Position position, bool second)
{
    Member & member = unit.members.at(board::leader);
    const int d = board::heading(position.facing);
    int bank = routes::stepBank(map, from, position, second);

    if (unit.timing->drive.at(bank).at(d).count == 0)
    {
        bank = 0;
    }

    unit.route.driveBank = bank;
    unit.route.elapsed = unit.route.frame = 0;
    member.endX = member.x + (step_x.at(d) * board::elevationStep);
    member.endY = member.y + ((position.y - from.y) * board::elevationStep) +
                  ((binary::parity(from.x) - binary::parity(position.x)) * halfStep) + board::risePixels(bank);
}

namespace
{

/* Search the occupied goal first. The fallback ring uses the charger's parity even though
   it is centered on the defender. */
bool pursue(Battlefield & battlefield, Unit & unit)
{
    const Position goal = battlefield.units.at(unit.target).position;
    unit.route.runs = {};

    for (int i = -1; i < occupancy_rules::outerCells; i++)
    {
        const Position position = i < 0 ? goal : ringCell(goal, binary::parity(unit.position.x), i);

        if (routeCost(battlefield, unit, position.x, position.y, true) == 0)
        {
            continue;
        }

        encodeRoute(battlefield, unit, false);

        if (unit.route.count != 0)
        {
            unit.route.goal = goal;
            return true;
        }
    }

    return false;
}

} // namespace

bool routes::reachedContact(BattleGame & game, Unit & unit)
{
    if (!unit.route.charging || (unit.target < 0) || !inContact(unit, game.battlefield.units.at(unit.target)))
    {
        return false;
    }

    unit.route = Route{.goal = unit.position};
    startCloseCombat(game, unit);
    return true;
}

namespace
{

bool pursueContact(BattleGame & game, Unit & unit)
{
    Route & route = unit.route;
    const Position position = unit.position;

    // Selecting the unit again during an interrupted charge can clear its target.
    if (route.charging && (unit.target < 0))
    {
        routes::stop(game, unit);
        return false;
    }

    if (route.charging && (route.count == 0))
    {
        if ((unit.movement == 0) || !pursue(game.battlefield, unit))
        {
            routes::stop(game, unit);
            return false;
        }
    }
    else if ((route.count == 0) && !sameTile(position, route.goal))
    {
        /* Clear all eight entries, including stale bytes left after a full eight-run segment. */
        memset(route.runs.data(), 0, sizeof route.runs);
        unit.stripped = true;
        findRoute(game.battlefield, unit, route.goal.x, route.goal.y, false, false);
    }

    return true;
}

bool startDrive(BattleGame & game, Unit & unit, int d, bool animate)
{
    Route & route = unit.route;
    const Position position = unit.position;
    const int cost = stepCost(game.battlefield, unit, position.x, position.y, d, true);

    if ((cost > unit.movement) || (cost >= route_flag::blocked))
    {
        routes::stop(game, unit);

        /* Price the step with the squad's new facing while the leader still displays the preceding
           direction. */
        if (!animate && unit.isSquad())
        {
            unit.position.facing = board::standing(d);
        }

        if (animate && unit.isSquad() && unit.arrived && (d != board::heading(position.facing)))
        {
            unit.position.facing = board::standing(d);
            route.heading = board::heading(position.facing);
            route.rotating = true;
        }

        return false;
    }

    const int speed = binary::signExtend(unit.unitType->speed);
    const int budget = unit.movement + (((unit.flags & unit_flag::fireAndMove) != 0U) ? 0 : speed);

    if (!unit.isAircraft() && ((((unit.flags & unit_flag::moveOrFire) != 0U) && (budget < 2 * speed)) ||
                               ((budget >= speed) && (budget - cost < speed))))
    {
        unit.flags &= ~unit_flag::moveOrFire;

        for (int bank = 0; bank < 4; bank++)
        {
            if (weapon_bank::value(unit.uses, bank) != 0)
            {
                unit.uses -= weapon_bank::cost(bank);
            }
        }

        /* A step after an immediate turn can consume the last use, leaving the active bank
           selected. */
        if (unit.uses != 0)
        {
            int & bank = game.battlefield.battle->bank;
            bank = weaponProfile(unit, bank).bank;
        }
    }

    unit.movement -= cost;
    unit.flags |= unit_flag::inTransit;
    route.active = true;
    route.next = board::adjacent(position, d);
    route.next.facing = board::withHeading(route.charging ? board::charging : board::advancing, d);
    route.elapsed = 0;

    /* Unanimated movement keeps a squad dug in through both halves of the step. Animated movement
       starts a walking pose. */
    if (animate)
    {
        game.events(battle_event::MotionStarted{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return true;
}

/* Snapping to the new heading resets a charge to idle. Arrival checks Snap Fire normally,
   and the next AI order can initiate contact from this cell. */
void snapHeading(Unit & unit, int direction)
{
    unit.position.facing = board::standing(direction);
    unit.route.charging = false;

    if (unit.unitType->isWide())
    {
        unit.stripped = unit.unmarkedRotation = false;
    }
}

// An interrupted move can leave a unit with a goal, although nothing moves it on.
bool isUnderWay(const Battlefield & battlefield, const Unit & unit)
{
    const Route & route = unit.route;
    const bool movesOn = routes::isPolled(battlefield, unit) || route.independent || route.finishing;
    return movesOn && (route.active || route.rotating || route.resume) && ((unit.flags & unit_flag::waiting) == 0U) &&
           !sameTile(unit.position, route.goal);
}

void waitForWay(const BattleGame & game, Unit & unit, int d)
{
    Route & route = unit.route;

    if (route.active)
    {
        // A squad that is already moving looks for a new path instead of trying the same tile again.
        route.count = unit.isSquad() ? 0 : route.count;
        game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    unit.position.facing = board::withHeading(board::advancing, d);
    unit.flags |= unit_flag::waiting;
    route.active = false;
    route.resume = true;
}

// Empty if no other unit is on the next tile. A charge doesn't avoid other units.
const Unit * unitInTheWay(const Battlefield & battlefield, const Unit & unit, int d)
{
    const Unit * blocker{};
    const int cost = stepCost(battlefield, unit, unit.position.x, unit.position.y, d, true, &blocker);
    return (cost == route_flag::blocked) && !unit.route.charging ? blocker : nullptr;
}

int obstacleAhead(const Battlefield & battlefield, const Unit & unit, int d)
{
    const Position next = board::adjacent(unit.position, d);
    const Cell * to = mapCell(battlefield.map, next.x, next.y);
    return (to != nullptr) ? binary::masked(to->feature, board::heightMask) : 0;
}

enum class StepStart : uint8_t
{
    Started, // Or turning, climbing or waiting first.
    Stopped,
    Blocked, // By a unit that stays there.
};

StepStart climb(BattleGame & game, Unit & unit, int obstacle)
{
    unit.route.active = true;
    unit.route.frame = 0;

    if (adjustFlight(game, unit, obstacle + flightClearance - unit.altitude))
    {
        return StepStart::Started;
    }

    routes::stop(game, unit);
    return StepStart::Stopped;
}

StepStart tryStep(BattleGame & game, Unit & unit)
{
    Route & route = unit.route;
    const Position position = unit.position;

    if (!pursueContact(game, unit))
    {
        return StepStart::Stopped;
    }

    if (route.count == 0)
    {
        routes::stop(game, unit);
        return StepStart::Stopped;
    }

    if ((unit.disabledSlots & drive_flag::destroyed) != 0U)
    {
        routes::stop(game, unit);
        return StepStart::Stopped;
    }

    const int d = route.runs.front().direction;
    const bool animate = (game.battlefield.turn == game.battlefield.viewer) || ((unit.flags & unit_flag::retreating) != 0U) ||
                         routes::isWatched(game, unit);

    if (!unit.isSquad())
    {
        if (animate && rotateUnit(unit, d, true))
        {
            return StepStart::Started;
        }

        if (!animate)
        {
            snapHeading(unit, d);
        }
    }

    if (const int obstacle = obstacleAhead(game.battlefield, unit, d); unit.isAircraft() && (obstacle > unit.altitude))
    {
        return climb(game, unit, obstacle);
    }

    if (const Unit * blocker = unitInTheWay(game.battlefield, unit, d); blocker != nullptr)
    {
        if (!animate || !isUnderWay(game.battlefield, *blocker))
        {
            return StepStart::Blocked;
        }

        waitForWay(game, unit, d);
        return StepStart::Started;
    }

    if (!startDrive(game, unit, d, animate))
    {
        return StepStart::Stopped;
    }

    if (!animate)
    {
        unit.arrived = false;
        unit.position.facing = route.next.facing;
        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
    }
    else if (unit.isSquad())
    {
        startWalk(game.battlefield,
                  unit,
                  CosmeticRandom{game.rng},
                  false,
                  routes::stepBank(game.battlefield.map, position, route.next, false));
    }
    else
    {
        unit.position.facing = route.next.facing;
        Member & member = unit.members.at(board::leader);
        member.x = position.x * board::tilePixels;
        member.y = groundY(game.battlefield.map, position);
        routes::driveHalf(game.battlefield.map, unit, position, route.next, false);
    }

    return StepStart::Started;
}

} // namespace

bool routes::isPolled(const Battlefield & battlefield, const Unit & unit)
{
    const Unit & selected = battlefield.units.at(battlefield.selected);
    return (&unit == &selected) || (battlefield.moveInFormation && sameDetachment(unit, selected));
}

bool routes::beginStep(BattleGame & game, Unit & unit)
{
    unit.route.resume = false;
    unit.flags &= ~unit_flag::waiting;

    if (&unit == &game.battlefield.units.at(game.battlefield.selected))
    {
        game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    StepStart result = tryStep(game, unit);

    // Look for a way around once. If another unit blocks that too, the move ends.
    if (result == StepStart::Blocked)
    {
        unit.route.count = 0;
        result = tryStep(game, unit);

        if (result != StepStart::Started)
        {
            const int heading = board::heading(unit.position.facing);
            stop(game, unit);
            unit.position.facing = board::withHeading(board::advancing, heading);
        }
    }

    return result == StepStart::Started;
}

bool continueRotation(BattleGame & game, Unit & unit)
{
    if (unit.route.resume)
    {
        unit.route.resume = false;

        if (unit.movement == 0)
        {
            routes::stop(game, unit);
            return false;
        }

        return routes::beginStep(game, unit);
    }

    if (!unit.route.rotating)
    {
        return false;
    }

    if (unit.route.inPlace && (unit.dugIn || !unit.isSquad()))
    {
        return rotateUnit(unit, board::heading(unit.position.facing), false);
    }

    if (unit.isSquad())
    {
        if (unit.areFollowersWalking())
        {
            return true;
        }

        /* Turning in place projects a new second-half pose without reserving or charging another
           step. */
        unit.route.rotating = false;
        unit.route.active = true;
        unit.route.next = unit.position;
        startWalk(game.battlefield, unit, CosmeticRandom{game.rng}, true, 0);
        /* The detachment projects onto its final bearing, but the saved pose records just the
           first octant of the turn. */
        unit.squadPose =
            static_cast<int16_t>(board::standing(nextHeading(unit.route.heading, board::heading(unit.position.facing))));
        return true;
    }

    const int facing = unit.position.facing;

    if ((unit.movement != 0) && routes::beginStep(game, unit))
    {
        return true;
    }

    /* A spent vehicle stops without an arrival callback. */
    routes::stop(game, unit);
    unit.position.facing = facing;
    return false;
}

/* Check the pixel target before each frame. Preserve overshoot within the pose but reset
   the delay at the midpoint. */
bool routes::driveTick(Unit & unit, int elapsed)
{
    Route & route = unit.route;
    Member & member = unit.members.at(board::leader);
    const auto & steps = unit.timing->drive.at(route.driveBank).at(board::heading(unit.position.facing));

    if (route.elapsed != 0)
    {
        route.elapsed -= elapsed;
    }

    while (route.elapsed <= 0)
    {
        if ((member.x == member.endX) && (member.y == member.endY))
        {
            return true;
        }

        if (route.frame >= steps.count)
        {
            route.frame = 0;
        }

        const MotionStep & step = steps.steps.at(route.frame++);
        member.x += step.dx;
        member.y += step.dy;
        route.elapsed += step.ms;
    }

    return false;
}

/* Check for overlap after clearing the old footprint but before updating coordinates. An
   uncleared spoke resolves to the mover itself and restores the original anchor. */
void routes::midpoint(Battlefield & battlefield, Unit & unit)
{
    Route & route = unit.route;
    const Position from = unit.position;
    bool reserved = true;

    /* If the phase poll clears the runs during a timed first-half wait, use the displayed
       action. The goal and facing still refer to the interrupted move. */
    if ((route.count == 0) && route.finishing && unit.isSquad())
    {
        const int d = binary::masked(unit.members.at(board::leader).action, 7U);
        Position next = board::adjacent(from, d);
        next.facing = board::withHeading(board::advancing, d);

        if (mapCell(battlefield.map, next.x, next.y) == nullptr)
        {
            next = from;
        }

        /* Clear only the origin. The requested cell is already reserved for the second half. */
        if (!sameTile(next, route.next))
        {
            battlefield.map.cells.at(cellIndex(battlefield.map, route.next.x, route.next.y)).reserved = true;
            reserved = false;
        }

        route.next = next;
    }

    routes::clearFootprint(battlefield, unit);

    /* Clearing the origin can leave secondary cells reserved. Recompute the overlap flag from
       the remaining reservations. */
    if (unit.unitType->isWide())
    {
        unit.flags &= ~unit_flag::footprintPending;
        forEachExtraTile(*unit.unitType,
                         route.next,
                         [&](Position tile)
                         {
                             if ((tile.x > 0) && (tile.x < battlefield.map.width) && !sameTile(tile, from) &&
                                 (routes::spoke(unit, from, tile.x, tile.y) < 0))
                             {
                                 unit.flags |= unit_flag::footprintPending;
                             }
                         });
    }

    unit.position = route.next;
    unit.unmarkedRotation = false;
    battlefield.map.cells.at(cellIndex(battlefield.map, unit.position.x, unit.position.y)).retainedTags = 0;
    unit.flags = (unit.flags & ~unit_flag::inTransit) | unit_flag::acted;
    unit.reserved = reserved;
    unit.stripped = false;
    route.elapsed = 0;

    if ((route.count != 0) && ((--route.runs.front().length) == 0U))
    {
        route.count--;
        const auto rest = std::span{route.runs}.subspan(1);
        memmove(route.runs.data(), rest.data(), rest.size_bytes());
    }

    updateLinesOfSight(battlefield, unit);
    refreshStructures(battlefield, from, unit.position);
}

// The crew of a vehicle starts its idle animation again on every tile.
void routes::restartIdle(const Unit & unit, UnitView & unitView)
{
    if (!unit.isSquad())
    {
        unitView.poseFrame.at(board::leader) = 0;
        unitView.poseDelay.at(board::leader) = 0;
    }
}

/* Off-camera movement delivers both pose callbacks synchronously. Each
   half still scatters the squad, and arrival can interrupt the whole run. */
bool routes::followAi(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;
    bool started = false;

    while (routes::beginStep(game, unit))
    {
        started = true;

        if (((unit.flags & unit_flag::waiting) != 0U) || isWatched(game, unit))
        {
            break;
        }

        const Position from = unit.position;
        routes::midpoint(battlefield, unit);

        if (isWatched(game, unit))
        {
            if (unit.isSquad())
            {
                startWalk(battlefield,
                          unit,
                          CosmeticRandom{game.rng},
                          true,
                          routes::stepBank(battlefield.map, from, unit.position, true));
            }

            break;
        }

        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
        unit.route.active = false;
        routes::restartIdle(unit, battlefield.viewOf(unit));
        /* Synchronous movement relocates the unit before the animation
           callback installs the new sprite runs, even on a camera pan. */
        battlefield.viewOf(unit).posePending = true;

        if (routes::reachedContact(game, unit))
        {
            break;
        }

        const bool interrupted = snapFire(game, unit);
        /* After Snap Fire only the leader changes action. Child sprites keep their snapped poses
           until the next order. */
        unit.dugIn = false;

        if (interrupted)
        {
            /* Return the camera to the arriving unit after Snap Fire pans to the reacting gunner. */
            if (&unit == &battlefield.units.at(battlefield.selected))
            {
                game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
            }

            routes::stop(game, unit);
            break;
        }

        // A charge that ends without contact needs a new order.
        if (unit.route.count == 0)
        {
            unit.route.charging = false;
            unit.position.facing = board::standing(board::heading(unit.position.facing));
            break;
        }
    }

    if (started && !unit.route.active && (&unit == &battlefield.units.at(battlefield.selected)))
    {
        game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return started;
}
