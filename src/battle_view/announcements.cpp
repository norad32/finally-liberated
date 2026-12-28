#include "fl/battle_view/announcements.hpp"
#include "battle_view/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/event.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/ui/battle_view.hpp"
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

void writeAutosave(Game & game)
{
    if ((game.options.autosave == 0) || (game.saves == nullptr))
    {
        return;
    }

    const auto saved = saveSlot(&game, 0, "AUTOSAVE");
    BattleView & view = *game.session.battleView;
    view.autosaveDue = !saved && (saved.error().kind == SaveFailure::Busy);

    if (view.autosaveDue)
    {
        return;
    }

    view.autosaveFailed = !saved;
    view.autosaveFailureShown = view.autosaveFailureShown && !saved;

    if (!saved)
    {
        std::println(stderr, "Cannot write the autosave: {}", saved.error().detail);
    }
}

void announce(Game & game, const battle_event::AutosaveDue & /*event*/)
{
    // The battle was never at rest during the whole last turn.
    game.session.battleView->autosaveFailed |= game.session.battleView->autosaveDue;
    writeAutosave(game);
}

} // namespace

void battle_announcements::writeDueAutosave(Game & game)
{
    if (game.session.battle && game.session.battleView->autosaveDue)
    {
        writeAutosave(game);
    }
}

void battle_announcements::listen(Game & game)
{
    game.events.add([&game](const Event & event)
                    { std::visit([&game](const auto & occurred) { announce(game, occurred); }, event); });
}
