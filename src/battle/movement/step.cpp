#include "battle/movement/step.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/rotation.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/movement/altitude.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/weapons/firing.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/buildings.hpp"
#include "fl/battle/contact.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>

namespace
{

constexpr int halfStep = 8;
constexpr int flightClearance = 32;

} // namespace

bool routes::isAnimated(const BattleGame & game, const Unit & unit)
{
    return (game.battlefield.currentPlayer == game.battlefield.viewer) || ((unit.flags & unit_flag::routed) != 0U) ||
           isWatched(game, unit);
}

bool routes::isWatched(const BattleGame & game, const Unit & unit)
{
    return (game.options.watch_ai != 0) && hasLineOfSight(game.battlefield.viewer, unit);
}

void routes::stop(const BattleGame & game, Unit & unit)
{
    game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    unit.position.facing = board::standing(board::facing(unit.position.facing));
    unit.flags &= ~(unit_flag::inTransit | unit_flag::waiting);

    if ((unit.flags & unit_flag::routed) == 0U)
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
int routes::stepSlope(const Map & map, Position from, Position position, bool second)
{
    const Tile * fromTile = mapTile(map, from.x, from.y);
    const Tile * toTile = mapTile(map, position.x, position.y);
    const Tile * here = second ? toTile : fromTile;
    const int shape = here->flags >> 7U;
    const int opposite = (second ? fromTile : toTile)->flags >> 7U;

    if ((binary::masked(here->feature, 4U) == 0) && (shape > 0) && (shape < board::firstFlatTile) &&
        (map.sets.at(binary::masked(here->flags, board::setMask)).kind != 0))
    {
        int rise = binary::masked(toTile->flags, board::elevationMask) - binary::masked(fromTile->flags, board::elevationMask);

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
    SquadMember & squadMember = unit.squadMembers.at(board::squadLeader);
    const int d = board::facing(position.facing);
    int slope = routes::stepSlope(map, from, position, second);

    if (unit.timing->drive.at(slope).at(d).count == 0)
    {
        slope = 0;
    }

    unit.route.driveSlope = slope;
    unit.route.driveFacing = d;
    unit.route.elapsed = unit.route.frame = 0;
    squadMember.endX = squadMember.x + (step_x.at(d) * board::elevationStep);
    squadMember.endY = squadMember.y + ((position.y - from.y) * board::elevationStep) +
                       ((binary::parity(from.x) - binary::parity(position.x)) * halfStep) + board::risePixels(slope);
}

namespace
{

/* Search the occupied goal first. The fallback ring uses the charger's parity even though
   it is centred on the defender. */
bool pursue(Battlefield & battlefield, Unit & unit)
{
    const Position goal = battlefield.units.at(unit.target).position;
    unit.route.runs = {};

    for (int i = -1; i < occupancy_rules::outerTiles; i++)
    {
        const Position position = i < 0 ? goal : ringTile(goal, binary::parity(unit.position.x), i);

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

bool isGroundTooHigh(const Battlefield & battlefield, const Unit & unit)
{
    const Tile * tile = mapTile(battlefield.map, unit.position.x, unit.position.y);
    return (tile == nullptr) || (binary::masked(tile->feature, board::heightMask) > board::elevationStep);
}

bool canOverrun(const Battlefield & battlefield, const Unit & attacker, int movementPoints)
{
    const Battle & battle = *battlefield.battle;

    if (!attacker.isFlyer() || !battlefield.units.at(battle.combatant.at(1)).isSquad() ||
        (battle.closeCombatScores.front().score == battle.closeCombatScores.at(1).score))
    {
        return false;
    }

    const int facing = board::facing(attacker.position.facing);
    const Position tilePosition = board::adjacent(attacker.position, facing);
    const Tile * tile = mapTile(battlefield.map, tilePosition.x, tilePosition.y);
    return (tile != nullptr) && (binary::masked(tile->feature, board::heightMask) <= attacker.altitude) &&
           (stepCost(battlefield, attacker, attacker.position.x, attacker.position.y, facing, true) <= movementPoints);
}

void startOverrun(BattleGame & game, Unit & attacker)
{
    Battlefield & battlefield = game.battlefield;
    attacker.recoil = attacker.recoilTime = battlefield.battle->poseTime.front() = 0;
    attacker.recoilPending = false;
    const Position next = board::adjacent(attacker.position, board::facing(attacker.position.facing));
    attacker.route = Route{.goal = next, .next = next, .active = true, .independent = true};
    attacker.route.next.facing = attacker.position.facing;
    attacker.flags |= unit_flag::inTransit;
    SquadMember & squadMember = attacker.squadMembers.at(board::squadLeader);
    squadMember.x = attacker.position.x * board::tilePixels;
    squadMember.y = groundY(battlefield.map, attacker.position);
    routes::driveHalf(battlefield.map, attacker, attacker.position, attacker.route.next, false);
    battlefield.battle->finishingStep = true;
    game.events(battle_event::MotionStarted{.unitIndex = battlefield.unitIndex(attacker)});
}

} // namespace

bool routes::isOverrunning(const Battlefield & battlefield, const Unit & unit)
{
    const Battle & battle = *battlefield.battle;
    return battle.activity.is(BattleActivity::CloseCombat) && unit.route.active &&
           (battlefield.unitIndex(unit) == battle.combatant.front());
}

void routes::fight(BattleGame & game, Unit & attacker)
{
    const int movementPoints = attacker.movementPoints;
    startCloseCombat(game, attacker);

    const Battlefield & battlefield = game.battlefield;

    if (battlefield.battle->activity.is(BattleActivity::CloseCombat) && canOverrun(battlefield, attacker, movementPoints))
    {
        startOverrun(game, attacker);
    }
}

bool routes::finishOverrun(BattleGame & game, Unit & unit)
{
    Battle & battle = *game.battlefield.battle;
    finishCloseCombat(game);

    if (battle.closeCombatScores.front().score > battle.closeCombatScores.at(1).score)
    {
        unit.route.independent = false;
        battle.activity.move();
        return true;
    }

    unit.route.active = unit.route.independent = false;
    unit.flags &= ~unit_flag::inTransit;

    // Otherwise the defender's animation is still running and ends the fight.
    if (battle.poseTime.at(1) == 0)
    {
        battle.activity.rest();
        game.events(battle_event::OrdersChanged{});
    }

    return false;
}

bool routes::reachedContact(BattleGame & game, Unit & unit)
{
    constexpr int fightingHeight = board::elevationStep;

    if (!unit.route.charging || (unit.target < 0) ||
        !inContactAt(unit, game.battlefield.units.at(unit.target), std::min(unit.altitude, fightingHeight)))
    {
        return false;
    }

    if (unit.altitude > fightingHeight)
    {
        if (isGroundTooHigh(game.battlefield, unit))
        {
            routes::stop(game, unit);
            return true;
        }

        if (adjustFlight(game, unit, fightingHeight - unit.altitude))
        {
            unit.route = Route{.goal = unit.position, .charging = true};
            return true;
        }
    }

    unit.route = Route{.goal = unit.position};
    routes::fight(game, unit);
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
        if ((unit.movementPoints == 0) || !pursue(game.battlefield, unit))
        {
            routes::stop(game, unit);
            return false;
        }
    }
    else if ((route.count == 0) && !sameTile(position, route.goal))
    {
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

    if ((cost > unit.movementPoints) || (cost >= route_flag::blocked))
    {
        routes::stop(game, unit);

        // The squad leader can still show the old facing when the new facing makes a step too costly.
        if (!animate && unit.isSquad())
        {
            unit.position.facing = board::standing(d);
        }

        if (animate && unit.isSquad() && unit.arrived && (d != board::facing(position.facing)))
        {
            unit.position.facing = board::standing(d);
            route.facing = board::facing(position.facing);
            route.rotating = true;
        }

        return false;
    }

    const int halfMovementRate = binary::signExtend(unit.unitType->halfMovementRate);
    const int adjustedMovementPoints =
        unit.movementPoints + (((unit.flags & unit_flag::fireAndMove) != 0U) ? 0 : halfMovementRate);

    if (!unit.isFlyer() &&
        ((((unit.flags & unit_flag::moveOrFire) != 0U) && (adjustedMovementPoints < 2 * halfMovementRate)) ||
         ((adjustedMovementPoints >= halfMovementRate) && (adjustedMovementPoints - cost < halfMovementRate))))
    {
        unit.flags &= ~unit_flag::moveOrFire;

        for (int bank = weapon_bank::primary; bank < weapon_bank::banks; bank++)
        {
            if (weapon_bank::value(unit.shotsRemaining, bank) != 0)
            {
                unit.shotsRemaining -= weapon_bank::cost(bank);
            }
        }

        /* A step after an immediate rotation can consume the last shot, leaving the active weapon bank
           selected. */
        if (unit.shotsRemaining != 0)
        {
            int & bank = game.battlefield.battle->bank;
            bank = weaponBank(unit, bank).bank;
        }
    }

    unit.movementPoints -= cost;
    unit.flags |= unit_flag::inTransit;
    // After rotating to fire, a squad can still be set to rotate in place.
    route.inPlace = false;
    route.active = true;
    route.next = board::adjacent(position, d);
    route.next.facing = board::withFacing(route.charging ? board::charging : board::advancing, d);
    route.elapsed = 0;

    /* Unanimated movement keeps a squad entrenched through both halves of the step. Animated movement
       starts a walking pose. */
    if (animate)
    {
        game.events(battle_event::MotionStarted{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return true;
}

/* Snapping to the new facing resets a charge to idle. Arrival checks Snap Fire normally,
   and the next AI order can initiate contact from this tile. */
void snapFacing(Unit & unit, int facing)
{
    unit.position.facing = board::standing(facing);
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
        route.count = unit.isSquad() ? 0 : route.count;
        game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    unit.position.facing = board::withFacing(board::advancing, d);
    unit.flags |= unit_flag::waiting;
    route.active = false;
    route.resume = true;
}

const Unit * unitInTheWay(const Battlefield & battlefield, const Unit & unit, int d)
{
    const Unit * blocker{};
    const int cost = stepCost(battlefield, unit, unit.position.x, unit.position.y, d, true, &blocker);
    return (cost == route_flag::blocked) && !unit.route.charging ? blocker : nullptr;
}

int obstacleAhead(const Battlefield & battlefield, const Unit & unit, int d)
{
    const Position next = board::adjacent(unit.position, d);
    const Tile * to = mapTile(battlefield.map, next.x, next.y);
    return (to != nullptr) ? binary::masked(to->feature, board::heightMask) : 0;
}

enum class StepStart : uint8_t
{
    Started,
    Stopped,
    Blocked,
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

    if ((unit.disabledWeaponSlotsAndDrive & drive_flag::destroyed) != 0U)
    {
        routes::stop(game, unit);
        return StepStart::Stopped;
    }

    const int d = route.runs.front().direction;
    const bool animate = routes::isAnimated(game, unit);

    if (!unit.isSquad())
    {
        if (animate && rotateUnit(unit, d, true))
        {
            return StepStart::Started;
        }

        if (!animate)
        {
            snapFacing(unit, d);
        }
    }

    if (const int obstacle = obstacleAhead(game.battlefield, unit, d); unit.isFlyer() && (obstacle > unit.altitude))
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
        positionSquadMembers(game, unit);
    }
    else if (unit.isSquad())
    {
        startWalk(game, unit, false, routes::stepSlope(game.battlefield.map, position, route.next, false));
    }
    else
    {
        unit.position.facing = route.next.facing;
        SquadMember & squadMember = unit.squadMembers.at(board::squadLeader);
        squadMember.x = position.x * board::tilePixels;
        squadMember.y = groundY(game.battlefield.map, position);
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

    if (result == StepStart::Blocked)
    {
        unit.route.count = 0;
        result = tryStep(game, unit);

        if (result != StepStart::Started)
        {
            const int facing = board::facing(unit.position.facing);
            stop(game, unit);
            unit.position.facing = board::withFacing(board::advancing, facing);
        }
    }

    return result == StepStart::Started;
}

bool continueRotation(BattleGame & game, Unit & unit)
{
    if (unit.route.resume)
    {
        unit.route.resume = false;

        if (unit.movementPoints == 0)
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

    if (unit.route.inPlace && (unit.entrenched || !unit.isSquad()))
    {
        return rotateUnit(unit, board::facing(unit.position.facing), false);
    }

    if (unit.isSquad())
    {
        if (unit.areSquadMembersWalking())
        {
            return true;
        }

        /* Turning in place projects a new second-half pose without reserving or charging another
           step. */
        unit.route.rotating = false;
        unit.route.active = true;
        unit.route.next = unit.position;
        startWalk(game, unit, true, 0);
        /* The detachment projects onto its final bearing, but the saved pose records just the
           first octant of the rotation. */
        unit.squadPose =
            static_cast<int16_t>(board::standing(nextFacing(unit.route.facing, board::facing(unit.position.facing))));
        return true;
    }

    const int facing = unit.position.facing;

    if ((unit.movementPoints != 0) && routes::beginStep(game, unit))
    {
        return true;
    }

    routes::stop(game, unit);
    unit.position.facing = facing;
    return false;
}

/* Check the pixel target before each frame. Preserve overshoot within the pose but reset
   the delay at the midpoint. */
bool routes::driveTick(Unit & unit, int elapsed)
{
    Route & route = unit.route;
    SquadMember & squadMember = unit.squadMembers.at(board::squadLeader);
    const auto & steps = unit.timing->drive.at(route.driveSlope).at(route.driveFacing);

    if (route.elapsed != 0)
    {
        route.elapsed -= elapsed;
    }

    while (route.elapsed <= 0)
    {
        if ((squadMember.x == squadMember.endX) && (squadMember.y == squadMember.endY))
        {
            return true;
        }

        if (route.frame >= steps.count)
        {
            route.frame = 0;
        }

        const MotionStep & step = steps.steps.at(route.frame++);
        squadMember.x += step.dx;
        squadMember.y += step.dy;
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

    /* If the activity poll clears the runs during a timed first-half wait, use the displayed
       action. The goal and facing still refer to the interrupted move. */
    if ((route.count == 0) && route.finishing && unit.isSquad())
    {
        const int d = binary::masked(unit.squadMembers.at(board::squadLeader).action, 7U);
        Position next = board::adjacent(from, d);
        next.facing = board::withFacing(board::advancing, d);

        if (mapTile(battlefield.map, next.x, next.y) == nullptr)
        {
            next = from;
        }

        if (!sameTile(next, route.next) && (routeBlocker(battlefield, unit, next.x, next.y) != nullptr))
        {
            next = route.next;
        }

        /* Clear only the origin. The requested tile is already reserved for the second half. */
        if (!sameTile(next, route.next))
        {
            battlefield.map.tiles.at(tileIndex(battlefield.map, route.next.x, route.next.y)).reserved = true;
            reserved = false;
        }

        route.next = next;
    }

    routes::clearFootprint(battlefield, unit);

    /* Clearing the origin can leave secondary tiles reserved. Recompute the overlap flag from
       the remaining reservations. */
    if (unit.unitType->isWide())
    {
        unit.flags &= ~unit_flag::footprintPending;
        forEachExtraTile(*unit.unitType,
                         route.next,
                         [&](Position tilePosition)
                         {
                             if ((tilePosition.x > 0) && (tilePosition.x < battlefield.map.width) &&
                                 !sameTile(tilePosition, from) &&
                                 (routes::spoke(unit, from, tilePosition.x, tilePosition.y) < 0))
                             {
                                 unit.flags |= unit_flag::footprintPending;
                             }
                         });
    }

    unit.position = route.next;
    unit.unmarkedRotation = false;
    battlefield.map.tiles.at(tileIndex(battlefield.map, unit.position.x, unit.position.y)).retainedTags = 0;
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
    refreshBuildings(battlefield, from, unit.position);
}

namespace
{

bool arriveUnseen(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;
    positionSquadMembers(game, unit);
    unit.route.active = false;
    game.events(battle_event::ArrivedUnseen{.unitIndex = battlefield.unitIndex(unit)});

    if (routes::reachedContact(game, unit))
    {
        return false;
    }

    const bool interrupted = snapFire(game, unit);
    /* After Snap Fire only the squad leader changes action. Squad member sprites keep their snapped poses
       until the next order. */
    unit.entrenched = false;

    if (interrupted)
    {
        if (&unit == &battlefield.units.at(battlefield.selected))
        {
            game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
        }

        routes::stop(game, unit);
        return false;
    }

    if (unit.route.count == 0)
    {
        unit.route.charging = false;
        unit.position.facing = board::standing(board::facing(unit.position.facing));
        game.events(battle_event::MotionStopped{.unitIndex = battlefield.unitIndex(unit)});
        return false;
    }

    return true;
}

} // namespace

/* Off-camera movement delivers both pose callbacks synchronously. Each
   half still repositions the squad members, and arrival can interrupt the whole run. */
bool routes::followAi(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;
    bool started = false;

    while (routes::beginStep(game, unit))
    {
        started = true;

        // A climb starts an animation without reserving the next tile.
        if (((unit.flags & unit_flag::inTransit) == 0U) || isWatched(game, unit))
        {
            break;
        }

        const Position from = unit.position;
        routes::midpoint(battlefield, unit);

        if (isWatched(game, unit))
        {
            if (unit.isSquad())
            {
                startWalk(game, unit, true, routes::stepSlope(battlefield.map, from, unit.position, true));
            }

            break;
        }

        if (!arriveUnseen(game, unit))
        {
            break;
        }
    }

    if (started && !unit.route.active && (&unit == &battlefield.units.at(battlefield.selected)))
    {
        game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return started;
}

void routes::continueUnseen(BattleGame & game, Unit & unit)
{
    if (arriveUnseen(game, unit))
    {
        followAi(game, unit);
    }
    else if (&unit == &game.battlefield.units.at(game.battlefield.selected))
    {
        game.events(battle_event::UnitActed{.unitIndex = game.battlefield.unitIndex(unit)});
    }
}
