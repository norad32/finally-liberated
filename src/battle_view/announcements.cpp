#include "fl/battle_view/announcements.hpp"
#include "battle_view/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/event.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include <print>
#include <variant>

namespace
{

template <typename Unseen>
void announce(const Game & /*game*/, const Unseen & /*event*/)
{
}

void announce(Game & game, const battle_event::TurnAnnounced & /*event*/)
{
    battle_view::announcePlayer(&game);
}

void announce(Game & game, const battle_event::BattleDecided & event)
{
    battle_view::announceResult(&game, event.winner ? &game.session.armies.at(*event.winner) : nullptr);
    game.session.battle->awaitingAnswer = game.screen == Screen::Vanquished;
}

// A new viewer starts without the marks of earlier moves.
void announce(Game & game, const battle_event::TurnStarted & /*event*/)
{
    Session & session = game.session;
    game.screen = Screen::Battle;

    if (isHuman(session, session.turn) && (session.viewer != session.turn))
    {
        session.departures_count = 0;
    }
}

void announce(Game & game, const battle_event::TurnPassed & /*event*/)
{
    game.screen = Screen::Battle;
}

void announce(Game & game, const battle_event::ReviewEnded & /*event*/)
{
    battle_view::review(&game);
}

void announce(Game & game, const battle_event::AutosaveDue & /*event*/)
{
    if ((game.options.autosave != 0) && (game.saves != nullptr) && !saveSlot(&game, 0, "AUTOSAVE"))
    {
        std::println(stderr, "Could not write autosave");
    }
}

} // namespace

void battle_announcements::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { announce(game, occurred); }, event); });
}
