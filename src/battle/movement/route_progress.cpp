#include "battle/movement/route_progress.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/combat/firing.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/step.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace
{

void flightTick(Unit * unit, int elapsed)
{
    const int dir = board::heading(unit->position.facing);
    const MotionStep & step = unit->timing->altitude.at(static_cast<size_t>(unit->flight_delta < 0)).at(dir);

    if (unit->flight_delay != 0)
    {
        unit->flight_delay -= elapsed;
    }

    while ((unit->flight_delay <= 0) && (unit->flight_delta != 0))
    {
        unit->flight_delta += step.dy;
        unit->flight_delay += step.ms;
    }
}

// Boarding and leaving a transport has its own motion.
bool isSquadWalking(const Unit & unit)
{
    if (((unit.flags & unit_flag::squad) != 0U) && (unit.transfer_action == 0))
    {
        for (size_t i = 0; i < unit.members.size(); i++)
        {
            if (unit.isWalking(i))
            {
                return true;
            }
        }
    }

    return false;
}

bool tickIndependent(MatchState * session, Unit * unit, int elapsed)
{
    Route * r = &unit->route;

    if (r->independent && (!r->active || r->turning))
    {
        /* No slow phase poll remains to advance the turn. The SET
           holds its first octant and a later order replaces the run. */
        if (r->turning)
        {
            r->active = false;
        }

        r->independent = false;
    }

    if (r->finishing || r->independent)
    {
        session->battle->finishing_step = true;
    }
    else if (!session->battle->phase.is(Phase::Moving) && !session->battle->phase.is(Phase::Withdrawing))
    {
        return true;
    }

    if (unit->flight_delta != 0)
    {
        flightTick(unit, elapsed);
        return true;
    }

    if (!r->active)
    {
        // A new order can replace the route while the models still take their last step.
        unit->arrived |= isSquadWalking(*unit);

        if (unit->arrived)
        {
            walkTick(unit, session->viewOf(*unit), elapsed);
        }

        if (r->finishing)
        {
            /* Stopping the leader for the announcement leaves each child's run callback active. */
            r->finishing = false;

            for (int j = 0; j < 4; j++)
            {
                if (unit->isWalking(j))
                {
                    r->finishing = true;
                }
            }
        }

        return true;
    }

    return false;
}

void finishDelayedStep(const BattleGame * game, Unit * unit)
{
    game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
    unit->route.active = false;
    unit->route.charging = false;
    unit->position.facing = board::standing(board::heading(unit->position.facing));

    if ((unit->flags & unit_flag::retreating) == 0U)
    {
        unit->flags &= ~unit_flag::acted;
    }
}

// Turning a squad repositions its members without entering a cell or triggering Snap Fire.
void advanceSquadTurn(BattleGame & game, Unit & unit, int elapsed)
{
    const auto & leader = unit.members.at(4);
    const int x = leader.x;
    const int y = leader.y;

    if (walkTick(&unit, game.session.viewOf(unit), elapsed))
    {
        unit.arrived = true;
        unit.route.active = false;
    }

    game.events(battle_event::SquadTurned{.dx = leader.x - x, .dy = leader.y - y});
}

bool advanceTravel(BattleGame * game, Unit * unit, int elapsed)
{
    Route * r = &unit->route;

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        if (!walkTick(unit, game->session.viewOf(*unit), elapsed))
        {
            return true;
        }
    }
    else if (r->turning || !routes::driveTick(unit, elapsed))
    {
        return true;
    }

    if ((unit->flags & unit_flag::inTransit) == 0U)
    {
        unit->arrived = (unit->flags & unit_flag::squad) != 0;
        routes::restartIdle(*unit, game->session.viewOf(*unit));

        if (r->finishing)
        {
            finishDelayedStep(game, unit);
            return true;
        }

        if (r->resume)
        {
            /* A timed pose prevents chaining and stops the loop. The next phase poll starts it again. */
            game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
            r->active = false;
            return true;
        }

        if (routes::reachedContact(game, unit))
        {
            return true;
        }

        if ((!r->charging || ((unit->flags & unit_flag::squad) == 0U)) && snapFire(game, unit))
        {
            routes::stop(game, unit);
        }
        else if ((r->count == 0) && ((unit->position.x != r->goal.x) || (unit->position.y != r->goal.y)))
        {
            /* Chain only while a run remains. At the end of a full segment the phase timer triggers a
               new search. */
            game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
            r->active = false;
            r->resume = true;
            r->charging = false;
            unit->position.facing = board::standing(board::heading(unit->position.facing));
        }
        else if (routes::beginStep(game, unit))
        {
            /* Only the leader retries at time zero when its callback chains the next step. */
            if ((unit->flags & unit_flag::squad) != 0U)
            {
                walkTick(unit, game->session.viewOf(*unit), 0);
            }
            else if (!r->turning && (unit->flight_delta == 0))
            {
                routes::driveTick(unit, 0);
            }
        }

        return true;
    }

    return false;
}

} // namespace

void advanceRoutes(BattleGame * game, int elapsed)
{
    MatchState * session = &game->session;
    session->battle->finishing_step = false;

    for (int i = session->count - 1; i >= 0; i--)
    {
        Unit * unit = &session->units.at(i);
        const Route * r = &unit->route;

        if (tickIndependent(session, unit, elapsed))
        {
            continue;
        }

        if (r->inPlace)
        {
            advanceSquadTurn(*game, *unit, elapsed);
            continue;
        }

        if (advanceTravel(game, unit, elapsed))
        {
            continue;
        }

        const Position from = unit->position;
        routes::midpoint(session, unit);

        if ((unit->flags & unit_flag::squad) != 0U)
        {
            startWalk(
                session, unit, CosmeticRandom{game->rng}, true, routes::stepBank(&session->map, from, unit->position, true));

            if (r->finishing)
            {
                unit->position.facing = from.facing;
            }

            walkTick(unit, session->viewOf(*unit), 0);
        }
        else
        {
            routes::driveHalf(&session->map, unit, from, unit->position, true);
            routes::driveTick(unit, 0);
        }
    }
}

namespace
{

/* Hidden movement snaps the squad again at the destination. Reset the delay but keep the
   next SET step for sprites whose action and coordinates did not change. */
void snapDestination(MatchState & session, const Unit * unit, CosmeticRandom random)
{
    UnitView & unitView = session.viewOf(*unit);
    std::array<int, board::squadMembers> next = {};
    std::array<std::array<int8_t, 2>, board::squadMembers> previous{};
    memcpy(previous.data(), unitView.scatter.data(), sizeof previous);

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        const int dir = board::heading(unit->position.facing);

        for (int i = 0; i < board::squadMembers; i++)
        {
            if (!unit->isAlive(i) || (unitView.pose_delay.at(i) <= 0) || ((i != 4) && (unitView.childDugIn != unit->dugIn)))
            {
                continue;
            }

            const UnitTiming & timing = memberTiming(unit->timing, i);
            const int length = unit->dugIn ? timing.dugIn.at(dir).count : timing.idleCount.at(dir);

            if (length != 0)
            {
                next.at(i) = (unitView.pose_frame.at(i) + 1) % length;
            }
        }
    }

    scatterSquadMembers(session, *unit, random);

    for (int i = 0; i < board::squadMembers; i++)
    {
        if (memcmp(previous.at(i).data(), unitView.scatter.at(i).data(), sizeof previous.at(i)) == 0)
        {
            unitView.pose_frame.at(i) = next.at(i);
        }
    }
}

bool isWaitingAtMidpoint(const Unit & unit)
{
    // A spent squad can finish its order while the leader is idle,
    // before the midpoint callback moves the sprites and logical cell.
    return ((unit.flags & unit_flag::squad) != 0U) && (unit.movement == 0) && (unit.second_half == 0) &&
           (unit.members.at(4).wait != 0);
}

bool resumeRoutes(BattleGame * game)
{
    MatchState * session = &game->session;

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        /* Poll only the selected route or formation. An unrelated squad can still be finishing a
           previous withdrawal. */
        if ((i != session->selected) &&
            (!session->moveInFormation || !routes::sameDetachment(unit, &session->units.at(session->selected))))
        {
            continue;
        }

        if (unit->flight_delta != 0)
        {
            return true;
        }

        if ((unit->flight_delay != 0) && unit->route.active)
        {
            unit->flight_delay = 0;

            if (routes::beginStep(game, unit))
            {
                return true;
            }
        }

        if (continueTurn(game, unit))
        {
            return true;
        }

        if (unit->route.active && !isWaitingAtMidpoint(*unit))
        {
            return true;
        }

        for (int j = 0; j < board::squadMembers; j++)
        {
            if (unit->isWalking(j))
            {
                return true;
            }
        }

        if (unit->route.active)
        {
            unit->route.count = 0;
            unit->route.goal = unit->position;
            unit->route.finishing = true;
            session->battle->finishing_step = true;
            game->events(battle_event::MotionStopped{.unitIndex = game->session.unitIndex(unit)});
        }
    }

    return false;
}

void finishRoutePoll(BattleGame * game)
{
    MatchState * session = &game->session;

    if (session->turn != session->owner)
    {
        Unit * f = &session->units.at(session->selected);

        if ((f->position.x != f->route.goal.x) || (f->position.y != f->route.goal.y))
        {
            if (f->movement == 0)
            {
                routes::stop(game, f);
            }
            else
            {
                session->battle->phase.move();

                if (!routes::followAi(game, f))
                {
                    session->battle->phase.rest();
                }
            }

            return;
        }

        if (!routes::isWatched(*game, *f))
        {
            snapDestination(*session, f, CosmeticRandom{game->rng});
        }

        return;
    }

    Unit & unit = session->units.at(session->selected);

    if (unit.flight_delay == 0)
    {
        if (!unit.route.inPlace || (session->battle->marker_time < 0))
        {
            session->battle->marker_time = 0;
        }

        if (unit.route.finishing)
        {
            game->events(battle_event::StepFinished{.unitIndex = session->selected});
        }
    }

    if (unit.route.inPlace)
    {
        game->events(battle_event::TurnedInPlace{});
        unit.route.inPlace = false;
    }

    unit.flight_delay = 0;
    game->events(battle_event::OrdersChanged{});
    game->events(battle_event::RangeRefreshed{.changed = updateRange(session)});
}

} // namespace

void pollRoutes(BattleGame * game)
{
    MatchState * session = &game->session;
    Unit * selected = &session->units.at(session->selected);

    if ((selected->recoil != 0) && !selected->route.active)
    {
        return;
    }

    if (session->battle->phase.is(Phase::FacingEnemy))
    {
        startCloseCombat(game, selected);
        return;
    }

    if (selected->route.charging && !selected->route.active)
    {
        if (routes::reachedContact(game, selected))
        {
            return;
        }

        const bool started =
            session->turn == session->owner ? routes::beginStep(game, selected) : routes::followAi(game, selected);

        if (!started && session->battle->phase.is(Phase::Moving))
        {
            session->battle->phase.rest();
        }

        return;
    }

    if (resumeRoutes(game))
    {
        return;
    }

    session->battle->phase.rest();

    if (selected->unitType->key == unit_key::dragster)
    {
        rebuildFields(session);
    }

    finishRoutePoll(game);
}
