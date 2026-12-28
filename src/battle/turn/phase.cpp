#include "fl/battle/phase.hpp"
#include "battle/turn/scoring.hpp"
#include "battle/turn/turn.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include <algorithm>
#include <array>
#include <optional>

namespace
{

bool passActivation(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    int next = nextArmy(battlefield, battlefield.currentPlayer);

    while ((next != battlefield.currentPlayer) && !hasOrders(battlefield, next))
    {
        next = nextArmy(battlefield, next);
    }

    if (next != battlefield.currentPlayer)
    {
        game.events(battle_event::ScoresSettled{});
        battlefield.currentPlayer = next;
        battle.activity.handOver();
    }
    else if (hasOrders(battlefield, battlefield.currentPlayer))
    {
        battle.activity.rest();
        battle.noSelection = true;

        if (battlefield.currentPlayer == battlefield.viewer)
        {
            cycleUnit(game, -1);
        }
    }
    else
    {
        return false;
    }

    game.events(battle_event::PhasePassed{});

    game.events(battle_event::AutosaveDue{});

    return true;
}

bool hasUnits(const Battlefield & battlefield, int armyIndex)
{
    return std::ranges::any_of(battlefield.allUnits(),
                               [armyIndex](const Unit & unit) { return (unit.armyIndex == armyIndex) && unit.isActive(); });
}

void closeReview(BattleGame & game)
{
    game.battlefield.review = 2;
    game.battlefield.battle->activity.handOver();

    game.events(battle_event::AutosaveDue{});

    game.events(battle_event::ReviewEnded{});
}

void startNextPhase(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    const bool detachmentMode = game.playMode != 0;
    const bool committed = detachmentMode && (battlefield.detachmentActivated == 1) && (battlefield.count > 0);
    const int outgoing = battlefield.currentPlayer;
    battle.outgoing = outgoing;
    finishOrders(battlefield, committed ? battlefield.units.at(battlefield.selected).detachment : -1);
    // The AI's repeat guard survives the human phase. A stationary
    // unit with the same movement and allowances is held on its next poll.

    if (detachmentMode && (battlefield.review == 0) && passActivation(game, battlefield, battle))
    {
        return;
    }

    for (;;)
    {
        battlefield.currentPlayer = detachmentMode ? 0 : nextArmy(battlefield, battlefield.currentPlayer);

        if ((battlefield.review != 0) && (battlefield.currentPlayer == 0))
        {
            closeReview(game);
            return;
        }

        battle.skippedOpponents = !detachmentMode && (battlefield.currentPlayer == outgoing);

        if (!scorePhase(game))
        {
            return;
        }

        // An army without units still pays for objectives and starts a phase, but can't play it.
        if (detachmentMode || (battlefield.review != 0) || hasUnits(battlefield, battlefield.currentPlayer))
        {
            break;
        }

        prepareTurn(game);
        refreshTurn(game);
    }

    finishTurn(game);
}

} // namespace

/* The current player and incoming allowances change before autosave, independently
   of which human owns the display. */
void passPhase(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battle->airStrikeUsed = false;

    if ((battlefield.currentPlayer == battlefield.viewer) && !battle->noSelection)
    {
        game.events(battle_event::PhaseEnding{});
    }

    battle->markerTime = marker_state::markerAbsent;

    startNextPhase(game, battlefield, *battle);
}

void endPlayerPhase(BattleGame & game)
{
    passPhase(game);

    // End Phase cycles after the autosave, even if a new turn opens
    // with a turn announcement for the same viewer.
    const auto & battlefield = game.battlefield;

    if ((game.playMode != 0) && battlefield.battle && !battlefield.battle->awaitingAnswer && (battlefield.review != 2) &&
        (battlefield.currentPlayer == battlefield.viewer) && !battlefield.battle->noSelection &&
        (battlefield.battle->activity.idle() || battlefield.battle->activity.is(BattleActivity::Handover)))
    {
        cycleUnit(game, battlefield.selected);
    }
}

void announcePhase(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    if ((battlefield.review != 0) && !isHuman(battlefield, battlefield.currentPlayer))
    {
        battlefield.battle->activity.rest();
        return;
    }

    battlefield.battle->awaitingStart = true;
    game.events(battle_event::PhaseAnnounced{});
}
