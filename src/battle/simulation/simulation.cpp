#include "fl/battle/simulation.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/route_progress.hpp"
#include "battle/movement/routed_units.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/moving_barrage.hpp"
#include "battle/weapons/recoil.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include <cstdint>
#include <tuple>

BattleActivityResult giveAiOrder(BattleGame & game)
{
    game.battlefield.battle->thinking = true;
    aiOrder(game);

    if (!game.battlefield.battle)
    {
        return BattleActivityResult::Stop;
    }

    game.battlefield.battle->thinking = false;

    return game.battlefield.battle->awaitingAnswer ? BattleActivityResult::Vanquished : BattleActivityResult::Stop;
}

BattleActivityResult dispatchActivity(BattleGame & game)
{
    Battle * battle = game.battlefield.battle.get();

    if (battle->activity.rotatingWith(battle->bank))
    {
        const int heading = board::heading(unitFrame(game.battlefield.units.at(game.battlefield.selected)));
        battle->activity.rest();

        if (battle->locationOrder)
        {
            fireAtLocation(game, battle->areaFocus);
        }
        else
        {
            fireSelected(game, "battle_dispatch:1");
        }

        rotateSquadToFire(game, heading);

        return BattleActivityResult::Continue;
    }

    if (battle->activity.is(BattleActivity::MovingBarrages))
    {
        pollMovingBarrages(game);

        return BattleActivityResult::Continue;
    }

    if (battle->activity.is(BattleActivity::MovingRoutedUnits))
    {
        moveRoutedUnits(game);

        return BattleActivityResult::Continue;
    }

    if (battle->activity.is(BattleActivity::Moving) || battle->activity.is(BattleActivity::FacingEnemy))
    {
        pollRoutes(game);

        return BattleActivityResult::Continue;
    }

    // A shot that lands late can interrupt the movement of routed units before the next player's phase.
    if (battle->activity.idle() && (game.battlefield.currentPlayer != game.battlefield.viewer) &&
        isHuman(game.battlefield, game.battlefield.currentPlayer) && (game.battlefield.review == 0))
    {
        battle->activity.handOver();
    }

    if (battle->activity.is(BattleActivity::Handover))
    {
        if ((game.battlefield.review == 0) || isHuman(game.battlefield, game.battlefield.currentPlayer))
        {
            return BattleActivityResult::Handover;
        }

        announcePhase(game);
        return BattleActivityResult::Stop;
    }

    if (isHuman(game.battlefield, game.battlefield.currentPlayer) || !battle->activity.idle() || battle->thinking)
    {
        return BattleActivityResult::Continue;
    }

    // Animations that are due now finish before the computer decides. With Game::searchStep they
    // run during its search instead.
    return game.searchStep == nullptr ? BattleActivityResult::Decide : giveAiOrder(game);
}

namespace
{

void releaseContact(BattleGame & game)
{
    Battle * battle = game.battlefield.battle.get();
    releaseMisses(*battle);
    const bool complete = battle->activity.is(BattleActivity::UnitDone);

    if (battle->activity.is(BattleActivity::Moving) && (game.battlefield.currentPlayer == game.battlefield.viewer))
    {
        /* Contact ends before the slow route poll, so the departing unit gets no new entering
           marker. */
        battle->markerTime = marker_state::markerAbsent;
        battle->routePreview = true;

        bool walking = false;

        /* Existing drive callbacks continue chaining
           until the next phase needs an activity poll. */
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

    battle->activity.rest();
    const bool reacting = battle->reacting;
    battle->reacting = false;

    if (complete || reacting || !snapFire(game, game.battlefield.units.at(game.battlefield.selected)))
    {
        const Battlefield & battlefield = game.battlefield;

        if (battlefield.currentPlayer != battlefield.viewer)
        {
            battle->noSelection = true;
        }
        else if ((complete || reacting) && !battle->noSelection && battlefield.units.at(battlefield.selected).detached)
        {
            battle->noSelection = true;
            replaceSelected(game);

            if (battle->noSelection)
            {
                passPhase(game);
            }
            else
            {
                game.events(battle_event::OrdersChanged{});
            }
        }
    }
}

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

    if (battle->activity.is(BattleActivity::FollowingShot) && (battle->volleyStart < battle->shotCount) &&
        (battle->shots.at(battle->volleyStart).target >= 0))
    {
        game.events(battle_event::UnitActed{.unitIndex = battle->shots.at(battle->volleyStart).target});
    }

    if (battle->activity.is(BattleActivity::FollowingShotToTile))
    {
        game.events(battle_event::ImpactAwaited{.tile = battle->areaFocus});
        constexpr int focusDelayMs = 10000;
        battle->activity.pause(focusDelayMs);
    }
    else if (battle->activity.is(BattleActivity::FollowingShot) && contact)
    {
        battle->activity.awaitImpact();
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

    if ((battle.activity.is(BattleActivity::Moving) || battle.activity.is(BattleActivity::MovingRoutedUnits) ||
         battle.activity.is(BattleActivity::RotatingToFire) || battle.finishingStep) &&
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

        unit.recoilBegan = unit.recoilPending;
        combat::tickRecoil(unit, unit.recoilBegan ? 0 : ms);
    }
}

} // namespace

bool stepBattle(BattleGame & game, int ms, StepView & view)
{
    Battle & battle = *game.battlefield.battle;
    battle.step++;

    if (battle.activity.countDown(ms))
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

    view.beforeMovingBarrages(ms);

    if ((battle.movingBarrageCount != 0) || (battle.pushCount != 0))
    {
        advanceMovingBarrages(game, ms);
    }

    view.afterMovingBarrages(ms);
    advanceProjectiles(game, ms);
    view.afterShots();

    if ((((battle.shotCount == 0) && (battle.blastCount == 0)) || battle.impactForgotten) &&
        battle.activity.is(BattleActivity::AwaitingImpact))
    {
        constexpr int pauseMs = 750;
        battle.activity.pause(pauseMs);
    }

    view.beforeUnits(ms);
    advanceUnits(game, ms);
    view.afterUnits(ms);
    return true;
}

bool advanceBattle(BattleGame & game)
{
    constexpr int stepMs = 10;
    constexpr uint32_t activitySteps = 20;
    const auto & battle = game.battlefield.battle;

    if (!battle)
    {
        return false;
    }

    game.now += stepMs;

    if ((battle->step + 1) % activitySteps == 0)
    {
        BattleActivityResult result = dispatchActivity(game);

        if (result == BattleActivityResult::Decide)
        {
            result = giveAiOrder(game);
        }

        if (result == BattleActivityResult::Handover)
        {
            announcePhase(game);
        }

        if (battle && battle->awaitingStart)
        {
            std::ignore = submit(game, battle_order::StartPhase{});
        }
    }

    if (!battle || (game.battlefield.review != 0))
    {
        return false;
    }

    StepView none;
    return stepBattle(game, (battle->speed + 1) * stepMs / 2, none);
}
