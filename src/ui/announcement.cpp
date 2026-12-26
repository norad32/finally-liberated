#include "battle/turn.hpp"
#include "battle/view.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <span>

namespace announcement_rules
{

constexpr int targetPointer = 9;
constexpr int mapTickMs = 250;
constexpr int deployTickMs = 10;

} // namespace announcement_rules

namespace
{

bool handleExit(Game * game, Input input)
{
    if ((input.type == EventType::Quit) || ((input.type == EventType::Key) && (input.key == key_code::escape)))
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

void restoreOccupancy(Session & session)
{
    // Route searches strip map tags. Restore occupancy before accepting orders.
    for (auto & unit : std::span{session.units}.first(session.count))
    {
        unit.stripped = false;

        if (unit.route.turning && (unit.route.count != 0) && !unit.route.active)
        {
            unit.reserved = false;
        }
    }
}

bool beginPlayerTurn(Game * game, Session * session)
{
    if (isHuman(*session, session->turn))
    {
        /* The outgoing player still owns the announcement
           and autosave. Only acknowledgement changes viewer. */
        const bool keepMarker = (game->shared_turn != 0) && (session->owner == session->turn) &&
                                !session->battle->no_selection && (session->battle->marker_time >= 0);
        const auto previous = session->selected;

        if (session->owner != session->turn)
        {
            session->departures_count = 0;
        }

        session->owner = session->turn;

        restoreOccupancy(*session);
        const int first = eligibleUnit(session, -1, game->shared_turn != 0);
        session->battle->no_selection = first < 0;

        if (first >= 0)
        {
            session->selected = first;
        }

        if (keepMarker && !session->battle->no_selection)
        {
            // Win32 clears the active unit but keeps the marker started
            // after autosaving. It attaches at its offset from the new unit.
            const auto from = session->units.at(previous).position;
            const auto to = session->units.at(session->selected).position;
            session->battleView->marker_dx = (from.x - to.x) * board::tilePixels;
            session->battleView->marker_dy = groundY(&session->map, from) - groundY(&session->map, to);
        }
        else
        {
            session->battle->marker_time = -1;
            session->battleView->marker_dx = session->battleView->marker_dy = session->battleView->marker_dz = 0;
        }

        session->pointer = announcement_rules::targetPointer;
        session->battleView->hide_hint = true;
        session->battleView->await_hover = true;

        battle_view::resetHoverOutsidePanel(game);

        if (session->battle->no_selection)
        {
            requestEndTurn(game);
            return true;
        }

        session->battle->bank = weapon_bank::selection(session->units.at(session->selected).uses);
        session->battle->range = 0;
        battle_view::aimSelected(*session);
        battle_sound::selectForBattle(*game, session->units.at(session->selected));
        battle_view::follow(game, &session->units.at(session->selected), battle_view::Framing::IncludeTarget);
        refreshSelection(session);
    }

    return false;
}

void handleButton(Game * game, Input input, Session * session)
{
    if ((game->screen == Screen::Briefing) || (game->screen == Screen::AiTurn) || (game->screen == Screen::HumanTurn))
    {
        const bool onButton = (game->x >= 300) && (game->x < 340) && (game->y >= 240) && (game->y < 280);

        if (input.type == EventType::Down)
        {
            game->pressed = static_cast<int>(onButton);
        }

        if (((input.type == EventType::Key) && (input.key == key_code::enter)) ||
            ((input.type == EventType::Up) && (game->pressed != 0) && onButton))
        {
            battle_sound::confirm(*game);

            if (session->battle)
            {
                game->hover_tick = game->now;
                game->pressed = 0;
                session->battle->pending = field_action::idle;
                session->battleView->repaint = true;
                game->screen = Screen::Battle;

                if (beginPlayerTurn(game, session))
                {
                    return;
                }

                return;
            }

            session->strategicMap.reset();
            game->screen = Screen::Deploy;
            game->timers.schedule(session->overview_timer, &session->map, announcement_rules::mapTickMs, game->now);

            for (int i = 0; i < session->count; i++)
            {
                scatterSquadMembers(game->session, session->units.at(i), CosmeticRandom{game->rng});
            }

            game->timers.schedule(session->deploy_timer, session, announcement_rules::deployTickMs, game->now);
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

void announcementInput(Game * game, Input input)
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
