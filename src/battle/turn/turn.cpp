#include "fl/battle/turn.hpp"
#include "battle/turn/round.hpp"
#include "battle/turn/scoring.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include <algorithm>
#include <array>
#include <optional>

namespace
{

// Alternating activations: the next army with a detachment left moves. False ends the round.
bool passActivation(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    int next = nextArmy(battlefield, battlefield.turn);

    while ((next != battlefield.turn) && !hasOrders(battlefield, next))
    {
        next = nextArmy(battlefield, next);
    }

    if (next != battlefield.turn)
    {
        // Keep the outgoing scores on the field until the handover card.
        game.events(battle_event::ScoresSettled{});
        battlefield.turn = next;
        battle.phase.handOver();
    }
    else if (hasOrders(battlefield, battlefield.turn))
    {
        battle.phase.rest();
        battle.noSelection = true;

        if (battlefield.turn == battlefield.viewer)
        {
            cycleUnit(game, -1);
        }
    }
    else
    {
        return false;
    }

    game.events(battle_event::TurnPassed{});

    game.events(battle_event::AutosaveDue{});

    return true;
}

bool hasUnits(const Battlefield & battlefield, int side)
{
    return std::ranges::any_of(battlefield.allUnits(),
                               [side](const Unit & unit) { return (unit.side == side) && unit.isActive(); });
}

void closeReview(BattleGame & game)
{
    game.battlefield.review = 2;
    game.battlefield.battle->phase.handOver();

    game.events(battle_event::AutosaveDue{});

    game.events(battle_event::ReviewEnded{});
}

void startNextTurn(BattleGame & game, Battlefield & battlefield, Battle & battle)
{
    const bool shared = game.sharedTurn != 0;
    const bool committed = shared && (battlefield.actionMode == 1) && (battlefield.count > 0);
    const int outgoing = battlefield.turn;
    battle.outgoing = outgoing;
    finishOrders(battlefield, committed ? battlefield.units.at(battlefield.selected).detachment : -1);
    // The AI's repeat guard survives the human turn. A stationary
    // unit with the same movement and allowances is held on its next poll.

    if (shared && (battlefield.review == 0) && passActivation(game, battlefield, battle))
    {
        return;
    }

    for (;;)
    {
        battlefield.turn = shared ? 0 : nextArmy(battlefield, battlefield.turn);

        // Once the result is known, the battle closes on the first army's turn.
        if ((battlefield.review != 0) && (battlefield.turn == 0))
        {
            closeReview(game);
            return;
        }

        battle.skippedOpponents = !shared && (battlefield.turn == outgoing);

        if (!scoreTurn(game))
        {
            return;
        }

        // An army without units still pays for objectives and starts a round, but can't play it.
        if (shared || (battlefield.review != 0) || hasUnits(battlefield, battlefield.turn))
        {
            break;
        }

        prepareRound(game);
        refreshRound(game);
    }

    finishRound(game);
}

} // namespace

/* The phase and incoming allowances change before autosave, independently
   of which human owns the display. */
void passTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battle->strikeUsed = false;

    if ((battlefield.turn == battlefield.viewer) && !battle->noSelection)
    {
        game.events(battle_event::TurnEnding{});
    }

    battle->markerTime = marker_state::markerAbsent;

    startNextTurn(game, battlefield, *battle);
}

void endPlayerTurn(BattleGame & game)
{
    passTurn(game);

    // End Turn cycles after the autosave, even if a new round opens
    // with a handover card for the same viewer.
    const auto & battlefield = game.battlefield;

    if ((game.sharedTurn != 0) && battlefield.battle && !battlefield.battle->awaitingAnswer && (battlefield.review != 2) &&
        (battlefield.turn == battlefield.viewer) && !battlefield.battle->noSelection &&
        (battlefield.battle->phase.idle() || battlefield.battle->phase.is(Phase::Handover)))
    {
        cycleUnit(game, battlefield.selected);
    }
}

void announceTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;

    if ((battlefield.review != 0) && !isHuman(battlefield, battlefield.turn))
    {
        battlefield.battle->phase.rest();
        return;
    }

    battlefield.battle->awaitingStart = true;
    game.events(battle_event::TurnAnnounced{});
}
