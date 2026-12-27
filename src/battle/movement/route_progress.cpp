#include "battle/movement/route_progress.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/step.hpp"
#include "battle/weapons/firing.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace
{

void flightTick(Unit & unit, int elapsed)
{
    const int dir = board::heading(unit.position.facing);
    const MotionStep & step = unit.timing->altitude.at(static_cast<size_t>(unit.flightDelta < 0)).at(dir);

    if (unit.flightDelay != 0)
    {
        unit.flightDelay -= elapsed;
    }

    while ((unit.flightDelay <= 0) && (unit.flightDelta != 0))
    {
        unit.flightDelta += step.dy;
        unit.flightDelay += step.ms;
    }
}

// Boarding and leaving a transport has its own motion.
bool isSquadWalking(const Unit & unit)
{
    return unit.isSquad() && (unit.transferAction == 0) && unit.isWalking();
}

bool tickIndependent(Battlefield & battlefield, Unit & unit, int elapsed)
{
    Route & route = unit.route;

    if (route.independent && (!route.active || route.rotating))
    {
        /* No slow phase poll remains to advance the turn. The SET
           holds its first octant and a later order replaces the run. */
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
    else if (!battlefield.battle->phase.is(Phase::Moving) && !battlefield.battle->phase.is(Phase::Withdrawing) &&
             !battlefield.battle->phase.is(Phase::RotatingToFire))
    {
        return true;
    }

    if (unit.flightDelta != 0)
    {
        flightTick(unit, elapsed);
        return true;
    }

    if (!route.active)
    {
        // A new order can replace the route while the models still take their last step.
        unit.arrived |= isSquadWalking(unit);

        if (unit.arrived)
        {
            walkTick(unit, battlefield.viewOf(unit), elapsed);
        }

        if (route.finishing)
        {
            /* Stopping the leader for the announcement leaves each child's run callback active. */
            route.finishing = unit.areFollowersWalking();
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
    unit.position.facing = board::standing(board::heading(unit.position.facing));

    if ((unit.flags & unit_flag::retreating) == 0U)
    {
        unit.flags &= ~unit_flag::acted;
    }
}

// Turning a squad repositions its members without entering a cell or triggering Snap Fire.
void advanceSquadRotation(BattleGame & game, Unit & unit, int elapsed)
{
    const auto & leader = unit.members.at(board::leader);
    const int x = leader.x;
    const int y = leader.y;

    if (walkTick(unit, game.battlefield.viewOf(unit), elapsed))
    {
        unit.arrived = true;
        unit.route.active = unit.route.rotating = false;
    }

    game.events(battle_event::SquadRotated{.dx = leader.x - x, .dy = leader.y - y});
}

bool advanceTravel(BattleGame & game, Unit & unit, int elapsed)
{
    Route & route = unit.route;

    if (unit.isSquad())
    {
        if (!walkTick(unit, game.battlefield.viewOf(unit), elapsed))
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
        routes::restartIdle(unit, game.battlefield.viewOf(unit));

        if (route.finishing)
        {
            finishDelayedStep(game, unit);
            return true;
        }

        if (route.resume)
        {
            /* A timed pose prevents chaining and stops the loop. The next phase poll starts it again. */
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
            // The other models still go to their places.
            route.finishing = game.battlefield.battle->finishingStep = unit.areFollowersWalking();
        }
        else if ((route.count == 0) && !sameTile(unit.position, route.goal))
        {
            /* Chain only while a run remains. At the end of a full segment the phase timer triggers a
               new search. */
            game.events(battle_event::MotionStopped{.unitIndex = game.battlefield.unitIndex(unit)});
            route.active = false;
            route.resume = true;
            route.charging = false;
            unit.position.facing = board::standing(board::heading(unit.position.facing));
        }
        else if (routes::beginStep(game, unit) && ((unit.flags & unit_flag::waiting) == 0U))
        {
            /* Only the leader retries at time zero when its callback chains the next step. */
            if (unit.isSquad())
            {
                walkTick(unit, game.battlefield.viewOf(unit), 0);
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

        if (tickIndependent(battlefield, unit, elapsed))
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

        const Position from = unit.position;
        routes::midpoint(battlefield, unit);

        if (unit.isSquad())
        {
            startWalk(battlefield,
                      unit,
                      CosmeticRandom{game.rng},
                      true,
                      routes::stepBank(battlefield.map, from, unit.position, true));

            if (route.finishing)
            {
                unit.position.facing = from.facing;
            }

            walkTick(unit, battlefield.viewOf(unit), 0);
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

/* Hidden movement snaps the squad again at the destination. Reset the delay but keep the
   next SET step for sprites whose action and coordinates did not change. */
void snapDestination(Battlefield & battlefield, const Unit & unit, CosmeticRandom random)
{
    UnitView & unitView = battlefield.viewOf(unit);
    std::array<int, board::squadMembers> next = {};
    std::array<std::array<int8_t, 2>, board::squadMembers> previous{};
    memcpy(previous.data(), unitView.scatter.data(), sizeof previous);

    if (unit.isSquad())
    {
        const int dir = board::heading(unit.position.facing);

        for (int i = 0; i < board::squadMembers; i++)
        {
            if (!unit.isAlive(i) || (unitView.poseDelay.at(i) <= 0) ||
                ((i != board::leader) && (unitView.childDugIn != unit.dugIn)))
            {
                continue;
            }

            const UnitTiming & timing = memberTiming(unit.timing, i);
            const int length = unit.dugIn ? timing.dugIn.at(dir).count : timing.idleCount.at(dir);

            if (length != 0)
            {
                next.at(i) = (unitView.poseFrame.at(i) + 1) % length;
            }
        }
    }

    scatterSquadMembers(battlefield, unit, random);

    for (int i = 0; i < board::squadMembers; i++)
    {
        if (memcmp(previous.at(i).data(), unitView.scatter.at(i).data(), sizeof previous.at(i)) == 0)
        {
            unitView.poseFrame.at(i) = next.at(i);
        }
    }
}

bool isWaitingAtMidpoint(const Unit & unit)
{
    // A spent squad can finish its order while the leader is idle,
    // before the midpoint callback moves the sprites and logical cell.
    return unit.isSquad() && (unit.movement == 0) && (unit.secondHalf == 0) && (unit.members.at(board::leader).wait != 0);
}

/* Poll only the selected route or formation. An unrelated squad can still be finishing a
   previous withdrawal. */
bool isPolled(const Battlefield & battlefield, const Unit & unit)
{
    const Unit & selected = battlefield.units.at(battlefield.selected);
    return (&unit == &selected) || (battlefield.moveInFormation && sameDetachment(unit, selected));
}

enum class PollResult : uint8_t
{
    Finished,
    Busy, // Moving, turning, climbing or waiting.
    StepStarted,
};

PollResult pollRoute(BattleGame & game, Unit & unit)
{
    const auto isStepping = [&unit] { return (unit.flags & unit_flag::inTransit) != 0U; };

    if (unit.flightDelta != 0)
    {
        return PollResult::Busy;
    }

    const bool stepping = isStepping();

    if ((unit.flightDelay != 0) && unit.route.active)
    {
        unit.flightDelay = 0;

        if (routes::beginStep(game, unit))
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

// Only one unit starts a step in each poll. The others get their turn in the next one.
bool resumeRoutes(BattleGame & game)
{
    bool busy = false;

    for (Unit & unit : game.battlefield.allUnits())
    {
        if (!isPolled(game.battlefield, unit))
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

    if (battlefield.turn != battlefield.viewer)
    {
        Unit & unit = battlefield.units.at(battlefield.selected);

        if (!sameTile(unit.position, unit.route.goal))
        {
            if (unit.movement == 0)
            {
                routes::stop(game, unit);
            }
            else
            {
                battlefield.battle->phase.move();

                if (!routes::followAi(game, unit))
                {
                    battlefield.battle->phase.rest();
                }
            }

            return;
        }

        if (!routes::isWatched(game, unit))
        {
            snapDestination(battlefield, unit, CosmeticRandom{game.rng});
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

    if (battlefield.battle->phase.is(Phase::FacingEnemy))
    {
        startCloseCombat(game, selected);
        return;
    }

    if (selected.route.charging && !selected.route.active)
    {
        if (routes::reachedContact(game, selected))
        {
            return;
        }

        const bool started =
            battlefield.turn == battlefield.viewer ? routes::beginStep(game, selected) : routes::followAi(game, selected);

        if (!started && battlefield.battle->phase.is(Phase::Moving))
        {
            battlefield.battle->phase.rest();
        }

        return;
    }

    if (resumeRoutes(game))
    {
        return;
    }

    battlefield.battle->phase.rest();

    if (selected.unitType->key == unit_key::dragster)
    {
        rebuildForceFields(battlefield);
    }

    finishRoutePoll(game);
}
