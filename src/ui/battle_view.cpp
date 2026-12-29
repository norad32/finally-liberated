#include "fl/ui/battle_view.hpp"
#include "battle_view/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/render/sprites.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace battle_layout
{

constexpr int altitudeScale = 64;
constexpr int viewColumns = 120;
constexpr int viewRows = 112;
constexpr int captionY = 220;
constexpr int captionShadow = 0x421;
constexpr int buttonX = 300;
constexpr int buttonY = 240;
constexpr int captionPercent = 85;
constexpr int victoryMessage = 10059;
constexpr int drawMessage = 10060;
constexpr int armyTypeName = 1013;
constexpr size_t captionBytes = 160;
constexpr size_t winnerBytes = 32;

} // namespace battle_layout

namespace
{

bool inView(const Session * session, const Unit * unit)
{
    int x = unit->position.x * board::tilePixels;
    int y = screenY(session->map, unit->position) - unit->altitude;

    if (((unit->flags & unit_flag::squad) != 0U) && (unit->route.active || unit->arrived))
    {
        x = unit->squadMembers.at(4).x;
        y = unit->squadMembers.at(4).y;
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        const Pixel offset = memberOffset(*unit, 4);
        x += offset.x;
        y += offset.y;
    }

    return (static_cast<unsigned>(x - (board::tilePixels * session->left)) <
            static_cast<unsigned>(viewport::width) * board::fullZoom / session->zoom) &&
           (static_cast<unsigned>(y - (board::tilePixels * session->top)) <
            static_cast<unsigned>(viewport::height) * board::fullZoom / session->zoom);
}

} // namespace

void followUnit(Game * game, const Unit * unit, bool pair)
{
    battle_view::follow(game, unit, pair ? battle_view::Framing::IncludeTarget : battle_view::Framing::UnitOnly);
}

/* Use sprite pixels to test visibility, but tile coordinates for centring. A short shot
   can bring both endpoints into view. */
void battle_view::follow(Game * game, const Unit * unit, Framing framing)
{
    Session * session = &game->session;

    if ((unit->flags & binary::bit(session->viewer)) == 0U)
    {
        return;
    }

    Position position = unit->position;
    position.y -= unit->altitude / battle_layout::altitudeScale;
    bool visible = inView(session, unit);

    if ((framing == Framing::IncludeTarget) && (unit->target >= 0))
    {
        const Unit * t = &session->units.at(unit->target);
        const Position q = t->position;
        position.y -= t->altitude / board::tilePixels;

        if ((abs(position.x - q.x) < (battle_layout::viewColumns / session->zoom) + 1) &&
            (abs(position.y - q.y) < battle_layout::viewRows / session->zoom))
        {
            visible = visible && inView(session, t);
            position.x = (position.x + q.x) / 2;
            position.y = (position.y + q.y) / 2;
        }
    }

    if (visible)
    {
        return;
    }

    // Deployment redraws the whole view every frame.
    if (!session->battle)
    {
        battle_view::centre(session, position);
        return;
    }

    battle_view::focus(game, position);
    session->battleView->repaint = true;
}

void drawSession(Game * game)
{
    Surface * out = &game->surface;
    Session * session = &game->session;

    if ((game->screen == Screen::Briefing) || (game->screen == Screen::AlternatePlayerHandover) ||
        (game->screen == Screen::PlayerHandover))
    {
        blit(out, &session->view.briefingBackground, 0, 0, 0, false);
        const int x = (canvas::width / 2) - (textWidth(game->font.asFile(), session->view.caption.data()) / 2);
        /* Shaded edge pixels overlap, so the clockwise order is visible. */
        static constexpr std::array<int, 4> dx = {{0, 1, 0, -1}};
        static constexpr std::array<int, 4> dy = {{-1, 0, 1, 0}};

        for (int i = 0; i < 4; i++)
        {
            paintText(out,
                      game->font.asFile(),
                      session->view.caption.data(),
                      x + dx.at(i),
                      battle_layout::captionY + dy.at(i),
                      battle_layout::captionShadow);
        }

        paintText(out, game->font.asFile(), session->view.caption.data(), x, battle_layout::captionY, palette::light);
        blit(out,
             &game->answers.front().art,
             (game->pressed != 0) ? 2 : 1,
             battle_layout::buttonX,
             battle_layout::buttonY,
             false);
        return;
    }

    if (session->battle)
    {
        drawBattle(game);
    }
    else
    {
        drawDeployment(game);
    }
}

namespace
{

void confirmEndPhase(Game * game)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;

    if (layoutPrompt(game, (battle->noSelection ? view.detachmentDoneQuestion : view.end_question).data()))
    {
        /* Prompt style 3 registers Right first, but places it on the right. */
        for (int i = 0; i < 2; i++)
        {
            session->battleView->arrows.at(i).command = game->answers.at(i).command;
            session->battleView->arrows.at(i).rect = game->answers.at(1 - i).rect;
        }

        game->focus = game->pressed = 0;
        game->screen = Screen::EndPhase;
    }
}

} // namespace

void requestEndPhase(Game * game)
{
    const Session & session = game->session;

    if ((session.currentPlayer != session.viewer) || !session.battle->activity.idle())
    {
        return;
    }

    if ((session.detachmentActivated != 1) || !submit(*game, battle_order::EndPhase{}))
    {
        confirmEndPhase(game);
    }
}

namespace battle_view
{

bool loadControls(Game * game, File resources)
{
    return loadDeployment(game, resources);
}

bool loadArtwork(Game * game)
{
    Session * session = &game->session;

    if (!imageLoad(game->root, "tga/batt_1.tga", &session->view.briefingBackground, true) ||
        !imageLoad(game->root, "tga/setup.tga", &session->view.setup, true))
    {
        return false;
    }

    // Every human sees dialogs in the style of their own army type.
    for (const Army & army : session->armies)
    {
        if (army.human && !loadWallpaper(*game, army.armyType == army_type::ork))
        {
            return false;
        }
    }

    return loadSprites(game);
}

bool start(Game * game)
{
    return startBattle(game);
}

void finish(Game * game)
{
    endBattle(game);
}

void handleDeployment(Game * game, Input input)
{
    deploymentInput(game, input);
}

void enterDeployment(Game * game, Position selected)
{
    centre(&game->session, selected);
    game->pressed = 0;
    game->session.view.deploymentFocus = deploymentListFocus;
    deploymentInput(game,
                    Input{
                        .type = EventType::Move,
                        .x = game->x,
                        .y = game->y,
                    });
}

void resetHoverOutsidePanel(Game * game)
{
    if (!panelHover(game))
    {
        game->session.battleView->key_hover = 0;
    }
}

void idleHover(Game * game)
{
    Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;

    /* An idle hover can pick a disembarking squad during
       its walk, before the next host presentation. */
    for (int i = 0; i < game->session.count; i++)
    {
        const Unit * f = &game->session.units.at(i);

        if ((((f->transferAction != 0) && !f->transportId) || f->route.independent) && view.repaint)
        {
            drawSprites(game);
            break;
        }
    }

    // After loading, wait until the units are drawn. Only then can the cursor find them.
    if (std::exchange(view.skipHover, false))
    {
        view.await_hover = true;
        return;
    }

    battleInput(game,
                Input{
                    .type = EventType::Move,
                    .key = game->session.battleView->shifted ? cursor_button::cursorShift : 0,
                    .x = game->x,
                    .y = game->y,
                });

    /* Reuse the first idle pick even if movement pans the field beneath a stationary mouse. */
    if (battle->routePreview && battle->activity.idle())
    {
        battle->routePreview = view.refresh_hint = false;
    }

    view.combat_hover = false;
}

void repeatScroll(Game & game)
{
    scroll_bar::repeat(game);
}

void boundScroll(Session & session)
{
    boundView(&session);
}

void centre(Session * session, Position position)
{
    centreView(session, position.x, position.y);
    boundView(session);
}

void focus(Game * game, Position position)
{
    centre(&game->session, position);
    /* Repaint even between consecutive pans. The next terrain pass can expose the intermediate
       backing pixels. */
    refreshBacking(game);
}

void clearSelectionMarker(Game * game)
{
    clearMarker(game);
}

void showPlayerHandover(Game * game)
{
    Session * session = &game->session;

    /* NewPlayer's validated format has a single name and turn number. */
    const char * format = session->battleView->turnAnnouncementFormat.data();
    const char * turn = strstr(format, "%d");
    const auto armyLeader = session->armies.at(session->currentPlayer).armyLeader;
    const int written = snprintf(session->view.caption.data(),
                                 session->view.caption.size(),
                                 "%s%.*s%d",
                                 armyLeader.data(),
                                 static_cast<int>(turn - format - 2),
                                 &session->battleView->turnAnnouncementFormat.at(2),
                                 session->turn);

    if (written < 0)
    {
        session->view.caption.front() = '\0';
    }

    game->pressed = 0;
    // In hot-seat play every player after the first uses the alternate handover.
    game->screen =
        ((isHotseat(*session) ? session->currentPlayer : static_cast<int>(session->currentPlayer != session->viewer)) != 0)
            ? Screen::AlternatePlayerHandover
            : Screen::PlayerHandover;
}

namespace
{

bool showVictory(Game * game, const std::array<char, battle_layout::captionBytes> & text, const char * name)
{
    Session * session = &game->session;
    auto & out = session->view.caption;
    size_t used = 0;
    size_t line = 0;
    size_t space = 0;

    for (size_t i = 0; text.at(i) != 0; i++)
    {
        if (text.at(i) == '~')
        {
            continue;
        }

        if ((text.at(i) == '%') && (text.at(i + 1) == 's'))
        {
            if (used + strlen(name) >= sizeof session->view.caption)
            {
                return false;
            }

            memcpy(&out.at(used), name, strlen(name));
            used += strlen(name);
            i++;
        }
        else
        {
            if (used + 1 >= sizeof session->view.caption)
            {
                return false;
            }

            out.at(used++) = text.at(i);
        }

        out.at(used) = 0;

        if (text.at(i) == '\n')
        {
            line = used;
        }

        if (text.at(i) == ' ')
        {
            space = used;
        }

        if ((space > line) &&
            (textWidth(game->font.asFile(), &out.at(line)) > canvas::width * battle_layout::captionPercent / board::percent))
        {
            if (used + 1 >= sizeof session->view.caption)
            {
                return false;
            }

            memmove(&out.at(space + 1), &out.at(space), used - space + 1);
            out.at(space) = '\n';
            line = space + 1;
            used++;
        }
    }

    if ((used == 0U) || !layoutPrompt(game, out.data()))
    {
        return false;
    }

    game->answers.front().rect.x = game->prompt.x + ((game->prompt.w - game->answers.front().rect.w) / 2);
    game->focus = game->pressed = 0;
    game->screen = Screen::Vanquished;
    return true;
}

} // namespace

void announceCasualtyScreen(Game * game, const Army * winner)
{
    std::array<char, battle_layout::captionBytes> text{};
    std::array<char, battle_layout::winnerBytes> name{};

    if (!message(resource(game->session.view.messages.asFile(), "MouseMess"),
                 winner == nullptr ? battle_layout::drawMessage : battle_layout::victoryMessage,
                 text.data(),
                 sizeof text))
    {
        return;
    }

    if (winner != nullptr)
    {
        Asset strings;

        if (!readAsset(game->root, "globstr.res", &strings) ||
            !message(resource(strings.asFile(), "Strings"),
                     battle_layout::armyTypeName + winner->armyType - army_type::imperial,
                     name.data(),
                     sizeof name))
        {
            return;
        }
    }

    static_cast<void>(showVictory(game, text, name.data()));
}

void review(Game * game)
{
    reviewResult(game);
}

} // namespace battle_view
