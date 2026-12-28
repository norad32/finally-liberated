#include "fl/battle/simulation.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/route_progress.hpp"
#include "battle/movement/withdraw.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "battle/weapons/recoil.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include <cstdint>
#include <tuple>

PhaseResult giveAiOrder(BattleGame & game)
{
    game.battlefield.battle->thinking = true;
    aiOrder(game);

    if (!game.battlefield.battle)
    {
        return PhaseResult::Stop;
    }

    game.battlefield.battle->thinking = false;

    return game.battlefield.battle->awaitingAnswer ? PhaseResult::Vanquished : PhaseResult::Stop;
}

PhaseResult dispatchPhase(BattleGame & game)
{
    Battle * battle = game.battlefield.battle.get();

    if (battle->phase.rotatingWith(battle->bank))
    {
        const int heading = board::heading(unitFrame(game.battlefield.units.at(game.battlefield.selected)));
        battle->phase.rest();

        if (battle->cellOrder)
        {
            fireCell(game, battle->areaFocus);
        }
        else
        {
            fireSelected(game, "battle_dispatch:1");
        }

        turnSquadToFire(game, heading);

        return PhaseResult::Continue;
    }

    if (battle->phase.is(Phase::PulsesActive))
    {
        pollPulses(game);

        return PhaseResult::Continue;
    }

    if (battle->phase.is(Phase::Withdrawing))
    {
        withdrawUnits(game);

        return PhaseResult::Continue;
    }

    if (battle->phase.is(Phase::Moving) || battle->phase.is(Phase::FacingEnemy))
    {
        pollRoutes(game);

        return PhaseResult::Continue;
    }

    // A shot that lands late can interrupt the withdrawal before the next player's turn.
    if (battle->phase.idle() && (game.battlefield.turn != game.battlefield.viewer) &&
        isHuman(game.battlefield, game.battlefield.turn) && (game.battlefield.review == 0))
    {
        battle->phase.handOver();
    }

    if (battle->phase.is(Phase::Handover))
    {
        if ((game.battlefield.review == 0) || isHuman(game.battlefield, game.battlefield.turn))
        {
            return PhaseResult::Handover;
        }

        announceTurn(game);
        return PhaseResult::Stop;
    }

    if (isHuman(game.battlefield, game.battlefield.turn) || !battle->phase.idle() || battle->thinking)
    {
        return PhaseResult::Continue;
    }

    // Animations that are due now finish before the computer decides. With Game::searchStep they
    // run during its search instead.
    return game.searchStep == nullptr ? PhaseResult::Decide : giveAiOrder(game);
}

namespace
{

void releaseContact(BattleGame & game)
{
    Battle * battle = game.battlefield.battle.get();
    releaseMisses(*battle);
    const bool complete = battle->phase.is(Phase::UnitDone);

    if (battle->phase.is(Phase::Moving) && (game.battlefield.turn == game.battlefield.viewer))
    {
        /* Contact ends before the slow route poll, so the departing unit gets no new entering
           marker. */
        battle->markerTime = marker_state::markerAbsent;
        battle->routePreview = true;

        bool walking = false;

        /* Existing drive callbacks continue chaining
           until the next turn needs a phase poll. */
        for (int i = 0; i < game.battlefield.count; i++)
        {
            Route & route = game.battlefield.units.at(i).route;

            if (route.active && !route.rotating)
            {
                route.independent = battle->finishingStep = true;
                walking = true;
            }
        }

        game.events(battle_event::MoveInterrupted{.walking = walking});
    }

    battle->phase.rest();
    const bool reacting = battle->reacting;
    battle->reacting = false;

    if (complete || reacting || !snapFire(game, game.battlefield.units.at(game.battlefield.selected)))
    {
        const Battlefield & battlefield = game.battlefield;

        if (battlefield.turn != battlefield.viewer)
        {
            battle->noSelection = true;
        }
        else if ((complete || reacting) && !battle->noSelection && battlefield.units.at(battlefield.selected).detached)
        {
            battle->noSelection = true;
            replaceSelected(game);

            if (battle->noSelection)
            {
                passTurn(game);
            }
            else
            {
                game.events(battle_event::OrdersChanged{});
            }
        }
    }
}

// Continues the battle after a pause, for example between a shot and its impact.
void expireDelay(BattleGame & game)
{
    Battle * battle = game.battlefield.battle.get();
    bool contact = false;

    for (int i = battle->volleyStart; !battle->impactForgotten && (i < battle->shotCount); i++)
    {
        if ((battle->shots.at(i).result != combat::ImpactResult::None) || (battle->shots.at(i).area != 0) ||
            battle->shots.at(i).isLifting())
        {
            contact = true;
        }
    }

    if (battle->phase.is(Phase::FollowingShot) && (battle->volleyStart < battle->shotCount) &&
        (battle->shots.at(battle->volleyStart).target >= 0))
    {
        game.events(battle_event::UnitActed{.unitIndex = battle->shots.at(battle->volleyStart).target});
    }

    if (battle->phase.is(Phase::FollowingShotToTile))
    {
        game.events(battle_event::ImpactAwaited{.tile = battle->areaFocus});
        constexpr int focusDelayMs = 10000;
        battle->phase.pause(focusDelayMs);
    }
    else if (battle->phase.is(Phase::FollowingShot) && contact)
    {
        battle->phase.awaitImpact();
    }
    else
    {
        releaseContact(game);
    }
}

void advanceUnits(BattleGame & game, int ms)
{
    Battlefield & battlefield = game.battlefield;
    const Battle & battle = *battlefield.battle;

    if ((battle.phase.is(Phase::Moving) || battle.phase.is(Phase::Withdrawing) || battle.phase.is(Phase::RotatingToFire) ||
         battle.finishingStep) &&
        (ms > 0))
    {
        advanceRoutes(game, ms);
    }

    for (Unit & unit : battlefield.allUnits())
    {
        if (unit.transferAction != 0)
        {
            transferTick(game, unit, ms);

            if (unit.transferAction != 0)
            {
                continue;
            }
        }

        // The first step only installs the recoil frame.
        unit.recoilBegan = unit.recoilPending;
        combat::tickRecoil(unit, unit.recoilBegan ? 0 : ms);
    }
}

} // namespace

bool stepBattle(BattleGame & game, int ms, StepView & view)
{
    Battle & battle = *game.battlefield.battle;
    battle.step++;

    if (battle.phase.countDown(ms))
    {
        expireDelay(game);

        // The last unit to act may be gone during the review, which closes the battle.
        if (!game.battlefield.battle)
        {
            return false;
        }
    }

    view.begin(ms);
    battle.rotationPending = false;

    if ((battle.poseTime.front() != 0) || (battle.poseTime.at(1) != 0))
    {
        advanceCloseCombat(game, ms);
    }

    view.beforePulses(ms);

    if ((battle.pulseCount != 0) || (battle.pushCount != 0))
    {
        advancePulses(game, ms);
    }

    view.afterPulses(ms);
    advanceProjectiles(game, ms);
    view.afterShots();

    if ((((battle.shotCount == 0) && (battle.blastCount == 0)) || battle.impactForgotten) &&
        battle.phase.is(Phase::AwaitingImpact))
    {
        constexpr int pauseMs = 750;
        battle.phase.pause(pauseMs);
    }

    view.beforeUnits(ms);
    advanceUnits(game, ms);
    view.afterUnits(ms);
    return true;
}

bool advanceBattle(BattleGame & game)
{
    constexpr int stepMs = 10;
    constexpr uint32_t phaseSteps = 20;
    const auto & battle = game.battlefield.battle;

    if (!battle)
    {
        return false;
    }

    game.now += stepMs;

    if ((battle->step + 1) % phaseSteps == 0)
    {
        PhaseResult result = dispatchPhase(game);

        if (result == PhaseResult::Decide)
        {
            result = giveAiOrder(game);
        }

        if (result == PhaseResult::Handover)
        {
            announceTurn(game);
        }

        if (battle && battle->awaitingStart)
        {
            std::ignore = submit(game, battle_command::StartTurn{});
        }
    }

    if (!battle || (game.battlefield.review != 0))
    {
        return false;
    }

    StepView none;
    return stepBattle(game, (battle->speed + 1) * stepMs / 2, none);
}
