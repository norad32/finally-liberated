#include "battle/movement/route_progress.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/step.hpp"
#include "battle/weapons/firing.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace
{

void flightTick(Unit & unit, int elapsed)
{
    const int facing = board::facing(unit.position.facing);
    const MotionStep & step = unit.timing->altitude.at(static_cast<size_t>(unit.flightDelta < 0)).at(facing);

    if (unit.flightDelay > 0)
    {
        unit.flightDelay -= elapsed;
    }

    while ((unit.flightDelay <= 0) && (unit.flightDelta != 0))
    {
        unit.flightDelta += step.dy;
        unit.flightDelay += step.ms;
    }

    // Zero means normal travel. Keep the completed climb pending until the next order poll,
    // even when this tick ended exactly on the last frame boundary.
    if (unit.flightDelay <= 0)
    {
        unit.flightDelay = -1;
    }
}

bool isSquadWalking(const Unit & unit)
{
    return unit.isSquad() && (unit.transferAction == 0) && unit.isWalking();
}

bool tickIndependent(const BattleGame & game, Unit & unit, int elapsed)
{
    Battlefield & battlefield = game.battlefield;
    Route & route = unit.route;

    if (route.independent && (!route.active || route.rotating))
    {
        /* The SET holds its first octant until a later order replaces the run. */
        if (route.rotating)
        {
            route.active = false;
        }

        route.independent = false;
    }

    if (route.finishing || route.independent)
    {
        battlefield.battle->finishingStep = true;
    }
    else if (!battlefield.battle->activity.is(BattleActivity::Moving) &&
             !battlefield.battle->activity.is(BattleActivity::MovingRoutedUnits) &&
             !battlefield.battle->activity.is(BattleActivity::RotatingToFire))
    {
        return true;
    }

    if ((unit.flightDelta != 0) || (unit.flightDelay != 0))
    {
        flightTick(unit, elapsed);
        return true;
    }

    if (!route.active)
    {
        // A new order can replace the route while the squad members still take their last step.
        unit.arrived |= isSquadWalking(unit);

        if (unit.arrived)
        {
            walkTick(game, unit, elapsed);
        }

        if (route.finishing)
        {
            /* Stopping the squad leader for the announcement leaves each squad member's run callback active. */
            route.finishing = unit.areSquadMembersWalking();
        }

        return true;
    }

    return false;
}

void finishDelayedStep(const BattleGame & game, Unit & unit)
{
    game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    unit.route.active = false;
    unit.route.charging = false;
    unit.position.facing = board::standing(board::facing(unit.position.facing));

    if ((unit.flags & unit_flag::routed) == 0U)
    {
        unit.flags &= ~unit_flag::acted;
    }
}

void advanceSquadRotation(const BattleGame & game, Unit & unit, int elapsed)
{
    const auto & squadLeader = unit.squadMembers.at(board::squadLeader);
    const int x = squadLeader.x;
    const int y = squadLeader.y;

    if (walkTick(game, unit, elapsed))
    {
        unit.arrived = true;
        unit.route.active = unit.route.rotating = false;
    }

    game.events(battle_event::SquadRotated{.dx = squadLeader.x - x, .dy = squadLeader.y - y});
}

bool advanceTravel(BattleGame & game, Unit & unit, int elapsed)
{
    Route & route = unit.route;

    if (unit.isSquad())
    {
        if (!walkTick(game, unit, elapsed))
        {
            return true;
        }
    }
    else if (route.rotating || !routes::driveTick(unit, elapsed))
    {
        return true;
    }

    if ((unit.flags & unit_flag::inTransit) == 0U)
    {
        unit.arrived = unit.isSquad();

        game.events(battle_event::TileEntered{.unitIndex = game.battlefield.unitIndex(unit)});

        if (route.finishing)
        {
            finishDelayedStep(game, unit);
            return true;
        }

        if (route.resume)
        {
            /* A timed pose prevents chaining and stops the loop. The next activity poll starts it again. */
            game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
            route.active = false;
            return true;
        }

        if (routes::reachedContact(game, unit))
        {
            return true;
        }

        if ((!route.charging || !unit.isSquad()) && snapFire(game, unit))
        {
            routes::stop(game, unit);
            route.finishing = game.battlefield.battle->finishingStep = unit.areSquadMembersWalking();
        }
        else if ((route.count == 0) && !sameTile(unit.position, route.goal))
        {
            /* Chain only while a run remains. At the end of a full segment the activity timer triggers a
               new search. */
            game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
            route.active = false;
            route.resume = true;
            route.charging = false;
            unit.position.facing = board::standing(board::facing(unit.position.facing));
        }
        else if (routes::beginStep(game, unit) && ((unit.flags & unit_flag::waiting) == 0U))
        {
            /* Only the squad leader retries at time zero when its callback chains the next step. */
            if (unit.isSquad())
            {
                walkTick(game, unit, 0);
            }
            else if (!route.rotating && (unit.flightDelta == 0))
            {
                routes::driveTick(unit, 0);
            }
        }

        return true;
    }

    return false;
}

} // namespace

void advanceRoutes(BattleGame & game, int elapsed)
{
    Battlefield & battlefield = game.battlefield;
    battlefield.battle->finishingStep = false;

    for (int i = battlefield.count - 1; i >= 0; i--)
    {
        Unit & unit = battlefield.units.at(i);
        const Route & route = unit.route;

        if (tickIndependent(game, unit, elapsed))
        {
            continue;
        }

        if (route.inPlace)
        {
            advanceSquadRotation(game, unit, elapsed);
            continue;
        }

        if (advanceTravel(game, unit, elapsed))
        {
            continue;
        }

        if (routes::isOverrunning(battlefield, unit) && !routes::finishOverrun(game, unit))
        {
            continue;
        }

        const Position from = unit.position;
        routes::midpoint(battlefield, unit);

        if (!routes::isAnimated(game, unit))
        {
            routes::continueUnseen(game, unit);
            continue;
        }

        if (unit.isSquad())
        {
            startWalk(game, unit, true, routes::stepSlope(battlefield.map, from, unit.position, true));

            if (route.finishing)
            {
                unit.position.facing = from.facing;
            }

            walkTick(game, unit, 0);
        }
        else
        {
            routes::driveHalf(battlefield.map, unit, from, unit.position, true);
            routes::driveTick(unit, 0);
        }
    }
}

namespace
{

void snapDestination(BattleGame & game, Unit & unit)
{
    const bool entrenched = unit.squadMembersEntrenched;
    const auto places = unit.memberOffsets;
    positionSquadMembers(unit, CosmeticRandom{game.random});
    game.events(battle_event::SquadSnapped{
        .unitIndex = game.battlefield.unitIndex(unit),
        .squadMembersWereEntrenched = entrenched,
        .previousPlaces = places,
    });
}

bool isWaitingAtMidpoint(const Unit & unit)
{
    // A spent squad can finish its order while the squad leader is idle,
    // before the midpoint callback moves the sprites and logical tile.
    return unit.isSquad() && (unit.movementPoints == 0) && (unit.secondHalf == 0) &&
           (unit.squadMembers.at(board::squadLeader).wait != 0);
}

enum class PollResult : uint8_t
{
    Finished,
    Busy,
    StepStarted,
};

PollResult pollRoute(BattleGame & game, Unit & unit)
{
    const auto isStepping = [&unit] { return (unit.flags & unit_flag::inTransit) != 0U; };

    if ((unit.flightDelta != 0) || (unit.route.active && (unit.flightDelay > 0)))
    {
        return PollResult::Busy;
    }

    const bool stepping = isStepping();

    if ((unit.flightDelay != 0) && unit.route.active)
    {
        unit.flightDelay = 0;

        const bool started = routes::isAnimated(game, unit) ? routes::beginStep(game, unit) : routes::followAi(game, unit);
        if (started)
        {
            return !stepping && isStepping() ? PollResult::StepStarted : PollResult::Busy;
        }
    }

    if (continueRotation(game, unit))
    {
        return !stepping && isStepping() ? PollResult::StepStarted : PollResult::Busy;
    }

    if ((unit.route.active && !isWaitingAtMidpoint(unit)) || unit.isWalking())
    {
        return PollResult::Busy;
    }

    if (unit.route.active)
    {
        unit.route.count = 0;
        unit.route.goal = unit.position;
        unit.route.finishing = true;
        game.battlefield.battle->finishingStep = true;
        game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return PollResult::Finished;
}

bool resumeRoutes(BattleGame & game)
{
    bool busy = false;

    for (Unit & unit : game.battlefield.allUnits())
    {
        if (!routes::isPolled(game.battlefield, unit))
        {
            continue;
        }

        const PollResult result = pollRoute(game, unit);

        if (result == PollResult::StepStarted)
        {
            return true;
        }

        busy |= result == PollResult::Busy;
    }

    return busy;
}

void finishRoutePoll(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    if (battlefield.currentPlayer != battlefield.viewer)
    {
        Unit & unit = battlefield.units.at(battlefield.selected);

        if (!sameTile(unit.position, unit.route.goal))
        {
            if (unit.movementPoints == 0)
            {
                routes::stop(game, unit);
            }
            else
            {
                battlefield.battle->activity.move();

                if (!routes::followAi(game, unit))
                {
                    battlefield.battle->activity.rest();
                }
            }

            return;
        }

        if (!routes::isWatched(game, unit))
        {
            snapDestination(game, unit);
        }

        return;
    }

    Unit & unit = battlefield.units.at(battlefield.selected);

    if (unit.flightDelay == 0)
    {
        if (!unit.route.inPlace || (battlefield.battle->markerTime < 0))
        {
            battlefield.battle->markerTime = 0;
        }

        if (unit.route.finishing)
        {
            game.events(battle_event::StepFinished{.unitIndex = battlefield.selected});
        }
    }

    if (unit.route.inPlace)
    {
        game.events(battle_event::RotatedInPlace{});
        unit.route.inPlace = false;
    }

    unit.flightDelay = 0;
    game.events(battle_event::OrdersChanged{});
    game.events(battle_event::RangeRefreshed{.changed = updateRange(battlefield)});
}

} // namespace

void pollRoutes(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Unit & selected = battlefield.units.at(battlefield.selected);

    if ((selected.recoil != 0) && !selected.route.active)
    {
        return;
    }

    if (selected.route.charging && (selected.flightDelta != 0))
    {
        return;
    }

    if (battlefield.battle->activity.is(BattleActivity::FacingEnemy))
    {
        routes::fight(game, selected);
        return;
    }

    if (selected.route.charging && !selected.route.active)
    {
        // The landing is complete. An overrun can start before the next movement poll.
        selected.flightDelay = 0;
        if (routes::reachedContact(game, selected))
        {
            return;
        }

        const bool started = battlefield.currentPlayer == battlefield.viewer ? routes::beginStep(game, selected)
                                                                             : routes::followAi(game, selected);

        if (!started && battlefield.battle->activity.is(BattleActivity::Moving))
        {
            battlefield.battle->activity.rest();
        }

        return;
    }

    if (resumeRoutes(game))
    {
        return;
    }

    battlefield.battle->activity.rest();

    if (selected.unitType->key == unit_key::dragster)
    {
        rebuildDeflectorShields(battlefield);
    }

    finishRoutePoll(game);
}
