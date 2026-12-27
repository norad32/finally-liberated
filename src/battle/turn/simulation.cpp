#include "fl/battle/simulation.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/close_combat.hpp"
#include "battle/combat/firing.hpp"
#include "battle/movement/route_progress.hpp"
#include "battle/movement/transport.hpp"
#include "battle/movement/withdraw.hpp"
#include "battle/turn/selection.hpp"
#include "battle/turn/turn.hpp"
#include "battle/weapons/pulse_field.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>

PhaseResult giveAiOrder(BattleGame * game)
{
    game->session.battle->thinking = true;
    aiOrder(game);

    if (!game->session.battle)
    {
        return PhaseResult::Stop;
    }

    game->session.battle->thinking = false;

    return game->session.battle->awaitingAnswer ? PhaseResult::Vanquished : PhaseResult::Stop;
}

PhaseResult dispatchPhase(BattleGame * game)
{
    Battle * battle = game->session.battle.get();

    if (battle->phase.turningWith(battle->bank))
    {
        battle->phase.rest();

        if (battle->cell_order)
        {
            fireCell(game, battle->area_focus);
        }
        else
        {
            fireSelected(game, "battle_dispatch:1");
        }

        return PhaseResult::Continue;
    }

    if (battle->phase.is(Phase::FieldsActive))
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

    if (battle->phase.is(Phase::Handover))
    {
        if ((game->session.review == 0) || isHuman(game->session, game->session.turn))
        {
            return PhaseResult::Handover;
        }

        playerDialog(game);
        return PhaseResult::Stop;
    }

    if (isHuman(game->session, game->session.turn) || !battle->phase.idle() || battle->thinking)
    {
        return PhaseResult::Continue;
    }

    // Animations that are due now finish before the computer decides. With Game::searchStep they
    // run during its search instead.
    return game->searchStep == nullptr ? PhaseResult::Decide : giveAiOrder(game);
}

namespace
{

void releaseContact(BattleGame * game)
{
    Battle * battle = game->session.battle.get();
    releaseMisses(battle);
    const bool complete = battle->phase.is(Phase::UnitDone);

    if (battle->phase.is(Phase::Moving) && (game->session.turn == game->session.owner))
    {
        /* Contact ends before the slow route poll, so the departing unit gets no new entering
           marker. */
        battle->marker_time = marker_state::markerAbsent;
        battle->route_preview = true;

        bool walking = false;

        /* Existing drive callbacks continue chaining
           until the next turn needs a phase poll. */
        for (int i = 0; i < game->session.count; i++)
        {
            Route * r = &game->session.units.at(i).route;

            if (r->active && !r->turning)
            {
                r->independent = battle->finishing_step = true;
                walking = true;
            }
        }

        game->events(battle_event::MoveInterrupted{.walking = walking});
    }

    battle->phase.rest();
    const bool reacting = battle->reacting;
    battle->reacting = false;

    if (complete || reacting || !snapFire(game, &game->session.units.at(game->session.selected)))
    {
        const MatchState * session = &game->session;

        if (session->turn != session->owner)
        {
            battle->no_selection = true;
        }
        else if ((complete || reacting) && !battle->no_selection && session->units.at(session->selected).detached)
        {
            /* Sequential play restarts at the first eligible local unit. */
            battle->no_selection = true;
            cycleUnit(game, -1);

            if (battle->no_selection)
            {
                advancePlayer(game);
            }
            else
            {
                game->events(battle_event::OrdersChanged{});
            }
        }
    }
}

// Continues the battle after a pause, for example between a shot and its impact.
void expireDelay(BattleGame * game)
{
    Battle * battle = game->session.battle.get();
    bool contact = false;

    for (int i = battle->volley_start; i < battle->shot_count; i++)
    {
        if ((battle->shots.at(i).result != combat::ImpactResult::None) || (battle->shots.at(i).area != 0) ||
            battle->shots.at(i).lift)
        {
            contact = true;
        }
    }

    if (battle->phase.is(Phase::FollowingShot) && (battle->volley_start < battle->shot_count) &&
        (battle->shots.at(battle->volley_start).target >= 0))
    {
        game->events(battle_event::UnitActed{.unitIndex = battle->shots.at(battle->volley_start).target});
    }

    if (battle->phase.is(Phase::FollowingShotToTile))
    {
        game->events(battle_event::ImpactAwaited{.tile = battle->area_focus});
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
    MatchState & session = game.session;
    const Battle & battle = *session.battle;

    if ((battle.phase.is(Phase::Moving) || battle.phase.is(Phase::Withdrawing) || battle.finishing_step) && (ms > 0))
    {
        advanceRoutes(&game, ms);
    }

    for (Unit & unit : std::span{session.units}.first(static_cast<size_t>(session.count)))
    {
        if (unit.transfer_action != 0)
        {
            transferTick(&game, &unit, ms);

            if (unit.transfer_action != 0)
            {
                continue;
            }
        }

        // The first step only installs the recoil frame.
        unit.recoil_began = unit.recoil_pending;
        combat::tickRecoil(unit, unit.recoil_began ? 0 : ms);
    }
}

} // namespace

bool stepBattle(BattleGame & game, int ms, StepView & view)
{
    Battle & battle = *game.session.battle;
    battle.step++;

    if (battle.phase.countDown(ms))
    {
        expireDelay(&game);

        // The last unit to act may be gone during the review, which closes the battle.
        if (!game.session.battle)
        {
            return false;
        }
    }

    view.begin(ms);
    battle.turn_pending = false;

    if ((battle.pose_time.front() != 0) || (battle.pose_time.at(1) != 0))
    {
        advanceCloseCombat(&game, ms);
    }

    view.beforeFields(ms);

    if ((battle.pulse_count != 0) || (battle.push_count != 0))
    {
        advancePulses(&game, ms);
    }

    view.afterFields(ms);
    advanceProjectiles(&game, ms);
    view.afterShots();

    if ((battle.shot_count == 0) && (battle.blast_count == 0) && battle.phase.is(Phase::AwaitingImpact))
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
    const auto & battle = game.session.battle;

    if (!battle)
    {
        return false;
    }

    game.now += stepMs;

    if ((battle->step + 1) % phaseSteps == 0)
    {
        PhaseResult result = dispatchPhase(&game);

        if (result == PhaseResult::Decide)
        {
            result = giveAiOrder(&game);
        }

        if (result == PhaseResult::Handover)
        {
            playerDialog(&game);
        }

        if (battle && battle->awaitingStart)
        {
            std::ignore = submit(game, battle_command::StartTurn{});
        }
    }

    if (!battle || (game.session.review != 0))
    {
        return false;
    }

    StepView none;
    return stepBattle(game, (battle->speed + 1) * stepMs / 2, none);
}
