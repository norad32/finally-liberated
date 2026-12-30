#include "battle_view/view.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include <array>
#include <tuple>

namespace handover_and_deployment
{

constexpr int targetCursor = 9;
constexpr int mapTickMs = 250;
constexpr int deployTickMs = 10;

} // namespace handover_and_deployment

namespace
{

bool handleExit(Game * game, Input input)
{
    if ((input.type == EventType::Quit) ||
        ((game->screen == Screen::Briefing) && (input.type == EventType::Key) && (input.key == key_code::escape)))
    {
        endSession(game);

        if (input.type == EventType::Quit)
        {
            game->screen = Screen::Confirm;
        }

        return true;
    }

    return false;
}

void startPhase(Game * game, Session * session)
{
    const Battle & battle = *session->battle;
    BattleView & view = *session->battleView;
    /* The outgoing player still owns the turn announcement
       and autosave. Only acknowledgement changes viewer. */
    const bool keepMarker =
        (game->playMode != 0) && (session->viewer == session->currentPlayer) && !battle.noSelection && (battle.markerTime >= 0);
    const int previous = session->selected;

    if (!submit(*game, battle_order::StartPhase{}) || !isHuman(*session, session->currentPlayer))
    {
        return;
    }

    if (keepMarker && !battle.noSelection)
    {
        // The marker survives the change of active unit
        // after autosaving, at the same offset from the new unit.
        const auto from = session->units.at(previous).position;
        const auto to = session->units.at(session->selected).position;
        view.marker_dx = (from.x - to.x) * board::tilePixels;
        view.marker_dy = groundY(session->map, from) - groundY(session->map, to);
    }
    else
    {
        session->battle->markerTime = -1;
        view.marker_dx = view.marker_dy = view.marker_dz = 0;
    }

    session->cursor = handover_and_deployment::targetCursor;
    view.hide_hint = true;
    view.await_hover = true;
    battle_view::resetHoverOutsidePanel(game);

    if (battle.noSelection)
    {
        requestEndPhase(game);
        return;
    }

    battle_sound::selectForBattle(*game, session->units.at(session->selected));
    battle_view::follow(game, &session->units.at(session->selected), battle_view::Framing::IncludeTarget);
    std::ignore = submit(*game, battle_order::ShowRange{});
}

// Once is enough, unless an autosave worked in between.
void reportAutosave(Game * game)
{
    BattleView & view = *game->session.battleView;

    if ((game->screen == Screen::Battle) && view.autosaveFailed && !view.autosaveFailureShown)
    {
        view.autosaveFailureShown = true;
        battle_view::showError(game, "The autosave failed. Save the game yourself to keep your progress.");
    }
}

void handleButton(Game * game, Input input, Session * session)
{
    if ((game->screen == Screen::Briefing) || (game->screen == Screen::AlternatePlayerHandover) ||
        (game->screen == Screen::PlayerHandover))
    {
        const bool onButton = (game->x >= 300) && (game->x < 340) && (game->y >= 240) && (game->y < 280);

        if (input.type == EventType::Down)
        {
            game->pressed = static_cast<int>(onButton);
        }

        if (((input.type == EventType::Key) && ((input.key == key_code::enter) || (input.key == key_code::escape))) ||
            ((input.type == EventType::Up) && (game->pressed != 0) && onButton))
        {
            battle_sound::confirm(*game);

            if (session->battle)
            {
                game->hover_tick = game->now;
                game->pressed = 0;
                session->battleView->repaint = true;
                startPhase(game, session);
                reportAutosave(game);
                return;
            }

            session->strategicMap.reset();
            game->screen = Screen::Deploy;
            game->timers.schedule(session->corner_map_timer, &session->map, handover_and_deployment::mapTickMs, game->now);

            for (int i = 0; i < session->count; i++)
            {
                positionSquadMembers(*game, session->units.at(i));
            }

            game->timers.schedule(session->deploy_timer, session, handover_and_deployment::deployTickMs, game->now);
            const Position selected = session->units.at(session->selected).position;
            battle_sound::selectForDeployment(*game, session->units.at(session->selected));
            battle_view::enterDeployment(game, selected);
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }
    }
}

} // namespace

void handoverAndDeploymentInput(Game * game, Input input)
{
    Session * session = &game->session;

    if (game->screen == Screen::Deploy)
    {
        battle_view::handleDeployment(game, input);
        return;
    }

    if (handleExit(game, input))
    {
        return;
    }

    if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
    {
        game->x = input.x;
        game->y = input.y;
    }

    handleButton(game, input, session);
}
