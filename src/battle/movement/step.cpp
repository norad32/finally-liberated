#include "battle/movement/step.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/combat/firing.hpp"
#include "battle/map/structures.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/orders.hpp"
#include "battle/movement/route_search.hpp"
#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include <cstdint>
#include <cstring>
#include <span>

namespace step_rules
{

constexpr int halfStep = 8;
constexpr int flightClearance = 32;

} // namespace step_rules

bool routes::isWatched(const BattleGame & game, const Unit & unit)
{
    return (game.options.watch_ai != 0) && isSeenBy(unit, game.session.owner);
}

void routes::stop(const BattleGame * game, Unit * unit)
{
    game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
    unit->position.facing = board::standing(board::heading(unit->position.facing));
    unit->flags &= ~unit_flag::inTransit;

    if ((unit->flags & unit_flag::retreating) == 0U)
    {
        unit->flags &= ~unit_flag::acted;
    }

    unit->route.active = false;
    unit->route.charging = false;
    unit->route.turning = false;
    unit->route.count = 0;
    unit->route.goal = unit->position;
}

namespace
{

/* Facing holds the requested direction while the SET action turns one octant at a time.
   Ties at four octants are directional. */
int nextHeading(int heading, int goal)
{
    const int delta = heading - goal;
    const int step = (delta < 4) && ((delta <= -4) || (delta > 0)) ? -1 : 1;
    return binary::masked((heading + step), board::directionMask);
}

} // namespace

bool turnUnit(Unit * unit, int d, bool moving)
{
    Route * route = &unit->route;
    const int heading = route->turning ? route->heading : board::heading(unit->position.facing);
    const int delta = heading - d;
    unit->position.facing = board::withHeading(moving ? board::advancing : unit->position.facing, d);
    route->turning = delta != 0;

    if (delta == 0)
    {
        return false;
    }

    if ((unit->unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit->stripped = unit->unmarked_turn = false;
    }

    route->heading = nextHeading(heading, d);
    route->active = moving;
    return true;
}

/* The departure and arrival halves use their own tile's slope. A level crossing can still
   pass over a half-level lip. */
int routes::stepBank(const Map * map, Position from, Position position, bool second)
{
    const Cell * left = mapCell(map, from.x, from.y);
    const Cell * right = mapCell(map, position.x, position.y);
    const Cell * here = second ? right : left;
    const int shape = here->flags >> 7U;
    const int opposite = (second ? left : right)->flags >> 7U;

    if ((binary::masked(here->feature, 4U) == 0) && (shape > 0) && (shape < board::firstFlatTile) &&
        (map->sets.at(binary::masked(here->flags, board::setMask)).kind != 0))
    {
        int rise = binary::masked(right->flags, board::elevationMask) - binary::masked(left->flags, board::elevationMask);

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

void routes::driveHalf(const Map * map, Unit * unit, Position from, Position position, bool second)
{
    Member * member = &unit->members.at(4);
    const int d = board::heading(position.facing);
    int bank = routes::stepBank(map, from, position, second);

    if (unit->timing->drive.at(bank).at(d).count == 0)
    {
        bank = 0;
    }

    unit->route.drive_bank = bank;
    unit->route.elapsed = unit->route.frame = 0;
    member->end_x = member->x + (step_x.at(d) * board::elevationStep);
    member->end_y = member->y + ((position.y - from.y) * board::elevationStep) +
                    ((binary::parity(from.x) - binary::parity(position.x)) * step_rules::halfStep) + board::risePixels(bank);
}

namespace
{

/* Search the occupied goal first. The fallback ring uses the charger's parity even though
   it is centered on the defender. */
bool pursue(MatchState * session, Unit * unit)
{
    const Position goal = session->units.at(unit->target).position;
    unit->route.runs = {};

    for (int i = -1; i < occupancy_rules::outerCells; i++)
    {
        const Position position = i < 0 ? goal : ringCell(goal, binary::parity(unit->position.x), i);

        if (routeCost(session, unit, position.x, position.y, true) == 0)
        {
            continue;
        }

        encodeRoute(session, unit, false);

        if (unit->route.count != 0)
        {
            unit->route.goal = goal;
            return true;
        }
    }

    return false;
}

} // namespace

bool routes::reachedContact(BattleGame * game, Unit * unit)
{
    if (!unit->route.charging || (unit->target < 0) || !inContact(unit, &game->session.units.at(unit->target)))
    {
        return false;
    }

    unit->route = Route{.goal = unit->position};
    startCloseCombat(game, unit);
    return true;
}

namespace
{

bool pursueContact(BattleGame * game, Unit * unit)
{
    Route * route = &unit->route;
    const Position position = unit->position;

    // Selecting the unit again during an interrupted charge can clear its target.
    if (route->charging && (unit->target < 0))
    {
        routes::stop(game, unit);
        return false;
    }

    if (route->charging && (route->count == 0))
    {
        if ((unit->movement == 0) || !pursue(&game->session, unit))
        {
            routes::stop(game, unit);
            return false;
        }
    }
    else if ((route->count == 0) && ((position.x != route->goal.x) || (position.y != route->goal.y)))
    {
        /* Clear all eight entries, including stale bytes left after a full eight-run segment. */
        memset(route->runs.data(), 0, sizeof route->runs);
        unit->stripped = true;
        findRoute(&game->session, unit, route->goal.x, route->goal.y, false, false);
    }

    return true;
}

bool startDrive(BattleGame * game, Unit * unit, int d, bool animate)
{
    Route * route = &unit->route;
    const Position position = unit->position;
    const int cost = stepCost(&game->session, unit, position.x, position.y, d, true);

    if ((cost > unit->movement) || (cost >= route_flag::blocked))
    {
        routes::stop(game, unit);

        /* Price the step with the squad's new facing while the leader still displays the preceding
           direction. */
        if (!animate && ((unit->flags & unit_flag::squad) != 0U))
        {
            unit->position.facing = board::standing(d);
        }

        if (animate && ((unit->flags & unit_flag::squad) != 0U) && unit->arrived && (d != board::heading(position.facing)))
        {
            unit->position.facing = board::standing(d);
            route->heading = board::heading(position.facing);
            route->turning = true;
        }

        return false;
    }

    const int speed = binary::signExtend(unit->unitType->speed);
    const int budget = unit->movement + (((unit->flags & unit_flag::fireAndMove) != 0U) ? 0 : speed);

    if (((unit->flags & unit_flag::aircraft) == 0U) &&
        ((((unit->flags & unit_flag::moveOrFire) != 0U) && (budget < 2 * speed)) ||
         ((budget >= speed) && (budget - cost < speed))))
    {
        unit->flags &= ~unit_flag::moveOrFire;

        for (int bank = 0; bank < 4; bank++)
        {
            if (weapon_bank::value(unit->uses, bank) != 0)
            {
                unit->uses -= weapon_bank::cost(bank);
            }
        }

        /* A step after an immediate turn can consume the last use, leaving the active bank
           selected. */
        if (unit->uses != 0)
        {
            int & bank = game->session.battle->bank;
            bank = weaponProfile(*unit, bank).bank;
        }
    }

    unit->movement -= cost;
    unit->flags |= unit_flag::inTransit;
    route->active = true;
    route->next = board::adjacent(position, d);
    route->next.facing = board::withHeading(route->charging ? board::charging : board::advancing, d);
    route->elapsed = 0;

    /* Unanimated movement keeps a squad dug in through both halves of the step. Animated movement
       starts a walking pose. */
    if (animate)
    {
        game->events(battle_event::MotionStarted{.unitIndex = game->session.unitIndex(unit)});
    }

    return true;
}

/* Snapping to the new heading resets a charge to idle. Arrival checks Snap Fire normally,
   and the next AI order can initiate contact from this cell. */
void snapHeading(Unit & unit, int direction)
{
    unit.position.facing = board::standing(direction);
    unit.route.charging = false;

    if ((unit.unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit.stripped = unit.unmarked_turn = false;
    }
}

} // namespace

bool routes::beginStep(BattleGame * game, Unit * unit)
{
    Route * route = &unit->route;
    route->resume = false;
    const Position position = unit->position;

    if (unit == &game->session.units.at(game->session.selected))
    {
        game->events(battle_event::UnitActed{.unitIndex = game->session.unitIndex(unit)});
    }

    if (!pursueContact(game, unit))
    {
        return false;
    }

    if (route->count == 0)
    {
        routes::stop(game, unit);
        return false;
    }

    const int d = route->runs.front().direction;
    const bool animate =
        (game->session.turn == game->session.owner) || ((unit->flags & unit_flag::retreating) != 0U) || isWatched(*game, *unit);

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        if (animate && turnUnit(unit, d, true))
        {
            return true;
        }

        if (!animate)
        {
            snapHeading(*unit, d);
        }
    }

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        const Position next = board::adjacent(position, d);
        const Cell * to = mapCell(&game->session.map, next.x, next.y);
        const int obstacle = (to != nullptr) ? binary::masked(to->feature, board::heightMask) : 0;

        if (obstacle > unit->altitude)
        {
            route->active = true;
            route->frame = 0;

            if (adjustFlight(game, unit, obstacle + step_rules::flightClearance - unit->altitude))
            {
                return true;
            }

            routes::stop(game, unit);
            return false;
        }
    }

    if (!startDrive(game, unit, d, animate))
    {
        return false;
    }

    if (!animate)
    {
        unit->arrived = false;
        unit->position.facing = route->next.facing;
        scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        startWalk(&game->session,
                  unit,
                  CosmeticRandom{game->rng},
                  false,
                  routes::stepBank(&game->session.map, position, route->next, false));
    }
    else
    {
        unit->position.facing = route->next.facing;
        Member * member = &unit->members.at(4);
        member->x = position.x * board::tilePixels;
        member->y = groundY(&game->session.map, position);
        routes::driveHalf(&game->session.map, unit, position, route->next, false);
    }

    return true;
}

bool continueTurn(BattleGame * game, Unit * unit)
{
    if (unit->route.resume)
    {
        unit->route.resume = false;

        if (unit->movement == 0)
        {
            routes::stop(game, unit);
            return false;
        }

        return routes::beginStep(game, unit);
    }

    if (!unit->route.turning)
    {
        return false;
    }

    if (unit->route.inPlace && (unit->dugIn || ((unit->flags & unit_flag::squad) == 0U)))
    {
        return turnUnit(unit, board::heading(unit->position.facing), false);
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        for (int i = 0; i < 4; i++)
        {
            if (unit->isWalking(i))
            {
                return true;
            }
        }

        /* Turning in place projects a new second-half pose without reserving or charging another
           step. */
        unit->route.turning = false;
        unit->route.active = true;
        unit->route.next = unit->position;
        startWalk(&game->session, unit, CosmeticRandom{game->rng}, true, 0);
        /* The detachment projects onto its final bearing, but the saved pose records just the
           first octant of the turn. */
        unit->squad_pose =
            static_cast<int16_t>(board::standing(nextHeading(unit->route.heading, board::heading(unit->position.facing))));
        return true;
    }

    const int facing = unit->position.facing;

    if ((unit->movement != 0) && routes::beginStep(game, unit))
    {
        return true;
    }

    /* A spent vehicle stops without an arrival callback. */
    routes::stop(game, unit);
    unit->position.facing = facing;
    return false;
}

/* Check the pixel target before each frame. Preserve overshoot within the pose but reset
   the delay at the midpoint. */
bool routes::driveTick(Unit * unit, int elapsed)
{
    Route * route = &unit->route;
    Member * member = &unit->members.at(4);
    const auto & steps = unit->timing->drive.at(route->drive_bank).at(board::heading(unit->position.facing));

    if (route->elapsed != 0)
    {
        route->elapsed -= elapsed;
    }

    while (route->elapsed <= 0)
    {
        if ((member->x == member->end_x) && (member->y == member->end_y))
        {
            return true;
        }

        if (route->frame >= steps.count)
        {
            route->frame = 0;
        }

        const MotionStep & step = steps.steps.at(route->frame++);
        member->x += step.dx;
        member->y += step.dy;
        route->elapsed += step.ms;
    }

    return false;
}

/* Check for overlap after clearing the old footprint but before updating coordinates. An
   uncleared spoke resolves to the mover itself and restores the original anchor. */
void routes::midpoint(MatchState * session, Unit * unit)
{
    Route * route = &unit->route;
    const Position from = unit->position;
    bool reserved = true;

    /* If the phase poll clears the runs during a timed first-half wait, use the displayed
       action. The goal and facing still refer to the interrupted move. */
    if ((route->count == 0) && route->finishing && ((unit->flags & unit_flag::squad) != 0U))
    {
        const int d = binary::masked(unit->members.at(4).action, 7U);
        Position next = board::adjacent(from, d);
        next.facing = board::withHeading(board::advancing, d);

        if (mapCell(&session->map, next.x, next.y) == nullptr)
        {
            next = from;
        }

        /* Clear only the origin. The requested cell is already reserved for the second half. */
        if ((next.x != route->next.x) || (next.y != route->next.y))
        {
            session->map.cells.at(cellIndex(session->map, route->next.x, route->next.y)).reserved = true;
            reserved = false;
        }

        route->next = next;
    }

    routes::clearFootprint(session, unit);

    /* Clearing the origin can leave secondary cells reserved. Recompute the overlap flag from
       the remaining reservations. */
    if ((unit->unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit->flags &= ~unit_flag::footprintPending;
        forEachExtraTile(*unit->unitType,
                         route->next,
                         [&](Position tile)
                         {
                             if ((tile.x > 0) && (tile.x < session->map.width) && ((tile.x != from.x) || (tile.y != from.y)) &&
                                 (routes::spoke(unit, from, tile.x, tile.y) < 0))
                             {
                                 unit->flags |= unit_flag::footprintPending;
                             }
                         });
    }

    unit->position = route->next;
    unit->unmarked_turn = false;
    session->map.cells.at(cellIndex(session->map, unit->position.x, unit->position.y)).retained_tags = 0;
    unit->flags = (unit->flags & ~unit_flag::inTransit) | unit_flag::acted;
    unit->reserved = reserved;
    unit->stripped = false;
    route->elapsed = 0;

    if ((route->count != 0) && ((--route->runs.front().length) == 0U))
    {
        route->count--;
        const auto rest = std::span{route->runs}.subspan(1);
        memmove(route->runs.data(), rest.data(), rest.size_bytes());
    }

    scanVisibility(session, unit);
    refreshStructures(session, from, unit->position);
}

// The crew of a vehicle starts its idle animation again on every tile.
void routes::restartIdle(const Unit & unit, UnitView & unitView)
{
    if ((unit.flags & unit_flag::squad) == 0U)
    {
        unitView.pose_frame.at(4) = 0;
        unitView.pose_delay.at(4) = 0;
    }
}

/* Off-camera movement delivers both pose callbacks synchronously. Each
   half still scatters the squad, and arrival can interrupt the whole run. */
bool routes::followAi(BattleGame * game, Unit * unit)
{
    MatchState * session = &game->session;
    bool started = false;

    while (routes::beginStep(game, unit))
    {
        started = true;

        if (isWatched(*game, *unit))
        {
            break;
        }

        const Position from = unit->position;
        routes::midpoint(session, unit);

        if (isWatched(*game, *unit))
        {
            if ((unit->flags & unit_flag::squad) != 0U)
            {
                startWalk(session,
                          unit,
                          CosmeticRandom{game->rng},
                          true,
                          routes::stepBank(&session->map, from, unit->position, true));
            }

            break;
        }

        scatterSquadMembers(game->session, *unit, CosmeticRandom{game->rng});
        unit->route.active = false;
        routes::restartIdle(*unit, session->viewOf(*unit));
        /* Synchronous movement relocates the unit before the animation
           callback installs the new sprite runs, even on a camera pan. */
        session->viewOf(*unit).pose_pending = true;

        if (routes::reachedContact(game, unit))
        {
            break;
        }

        const bool interrupted = snapFire(game, unit);
        /* After Snap Fire only the leader changes action. Child sprites keep their snapped poses
           until the next order. */
        unit->dugIn = false;

        if (interrupted)
        {
            /* Return the camera to the arriving unit after Snap Fire pans to the reacting gunner. */
            if (unit == &session->units.at(session->selected))
            {
                game->events(battle_event::UnitActed{.unitIndex = game->session.unitIndex(unit)});
            }

            routes::stop(game, unit);
            break;
        }

        // A charge that ends without contact needs a new order.
        if (unit->route.count == 0)
        {
            unit->route.charging = false;
            unit->position.facing = board::standing(board::heading(unit->position.facing));
            break;
        }
    }

    if (started && !unit->route.active && (unit == &session->units.at(session->selected)))
    {
        game->events(battle_event::UnitActed{.unitIndex = game->session.unitIndex(unit)});
    }

    return started;
}
