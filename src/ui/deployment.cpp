#include "fl/battle/deployment.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/platform/files.hpp"
#include "fl/render/terrain.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/button.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <tuple>

namespace deployment_layout
{

constexpr int dialogPrefix = 10;
constexpr int dialogItems = 19;
constexpr int listType = 6;
constexpr int dialogId = 121;
constexpr int dialogTail = 30;
constexpr int controlCount = 18;
constexpr int helpMessage = 0x275e;
constexpr int rowWidth = 120;
constexpr int unitCentre = 563;
constexpr int lineSpacing = 10;
constexpr int frameTop = 189;
constexpr int frameWidth = 140;
constexpr int frameHeight = 101;
constexpr int listX = 491;
constexpr int listBottom = 289;
constexpr int innerWidth = 139;
constexpr int listRight = 629;
constexpr int listY = 190;
constexpr int innerHeight = 100;
constexpr int rowHeight = 33;
constexpr int selection = 0x1800;
constexpr int rowEdge = 32;
constexpr int labelBytes = 48;
constexpr int labelX = 551;
constexpr int firstLine = 6;
constexpr int secondLine = 17;
constexpr int iconSide = 20;
constexpr int iconX = 493;
constexpr int iconTop = 5;
constexpr int nameTop = 7;
constexpr int scrollX = 612;
constexpr int scrollY = 191;
constexpr int trackWidth = 16;
constexpr int trackHeight = 97;
constexpr int trackEdge = 628;
constexpr int borderHeight = 98;
constexpr int trackBottom = 288;
constexpr int leftEdge = 611;
constexpr Rect bar = {.x = scrollX, .y = scrollY, .w = trackWidth, .h = trackHeight};
constexpr int hintX = 5;
constexpr int hintY = 453;
constexpr int hintWidth = 472;
constexpr int hintHeight = 24;
constexpr int linePitch = 12;
constexpr int halfRows = 56;
constexpr int mapMargin = 8;
constexpr int rows = 112;
constexpr int blockedCursor = 9;
constexpr int outsideMessage = 0x2733;
constexpr int blockedMessage = 0x2732;
constexpr int terrainBytes = 40;
constexpr int firstTerrain = 11000;
constexpr int extraHint = 0x275d;

} // namespace deployment_layout

namespace deployment_id
{

constexpr int zoomIn = 1030;
constexpr int zoomOut = 1040;
constexpr int north = 2000;
constexpr int transport = 3030;
constexpr int entrench = 3040;
constexpr int centre = 3080;
constexpr int codexButton = 3130;
constexpr int detachment = 3100;
constexpr int finish = 3140;
constexpr int objective = 3150;
constexpr int widthButton = 3230;

} // namespace deployment_id

bool loadDeployment(Game * game, File resources)
{
    Session * session = &game->session;
    Reader reader = resource(resources, session->armyType == army_type::ork ? "OrkBrief" : "NewBrief");
    take(&reader, deployment_layout::dialogPrefix);

    if ((word(&reader) != deployment_layout::dialogItems) || (dword(&reader) != deployment_layout::listType) ||
        (dword(&reader) != deployment_layout::dialogId))
    {
        return false;
    }

    take(&reader, deployment_layout::dialogTail);
    // Later humans reuse the first one's shared assets, but a restored battle has none yet.
    const bool reuse = (session->viewer != firstHuman(*session)) && !session->restored;

    if (reuse)
    {
        for (int i = 0; i < deployment_layout::controlCount; i++)
        {
            session->view.controls.at(i).art = {};
            session->view.controls.at(i) = Button{};
        }

        session->view.setup = {};
    }

    for (int i = 0; i < deployment_layout::controlCount; i++)
    {
        if (!readButton(&session->view.controls.at(i), game->root, &reader))
        {
            return false;
        }
    }

    if (reuse)
    {
        return true;
    }

    return readAsset(game->root, "char77.fnt", &session->view.small_font) &&
           readAsset(game->root, "tactical.res", &session->view.messages) &&
           message(resource(session->view.messages.asFile(), "MouseMess"),
                   deployment_layout::helpMessage,
                   session->view.leave.data(),
                   sizeof session->view.leave) &&
           imageLoad(game->root, "bin/scroll.img", &session->view.scroll, false) &&
           imageLoad(game->root, "bin/mousex.img", &session->view.cursors, false);
}

/* The same list control alternates between units of the active detachment
   and the heads of all local detachments. */
namespace
{

int rowUnit(const Session * session, int row)
{
    const int detachment = session->units.at(session->selected).detachment;

    for (int i = 0; i < session->count; i++)
    {
        if ((session->units.at(i).armyIndex != session->viewer) || ((session->units.at(i).flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        if (session->moveInFormation)
        {
            if ((i != 0) && (session->units.at(i - 1).armyIndex == session->viewer) &&
                (session->units.at(i - 1).detachment == session->units.at(i).detachment))
            {
                continue;
            }
        }
        else if (session->units.at(i).detachment != detachment)
        {
            continue;
        }

        if ((row--) == 0)
        {
            return i;
        }
    }

    return -1;
}

struct DeploymentList
{
    int row{};
    int count{};
};

DeploymentList deploymentList(const Session * session)
{
    DeploymentList list;

    for (;; list.count++)
    {
        const int id = rowUnit(session, list.count);

        if (id < 0)
        {
            return list;
        }

        if (id == session->selected)
        {
            list.row = list.count;
        }
    }
}

void centreText(Surface * out, File font, int x, int y, const char * text, int ink)
{
    paintText(out, font, text, x - (textWidth(font, text) / 2), y, ink);
}

/* Measure with the counter font but paint with the smaller body font. A space at the saved
   word boundary participates in centring. */
void drawUnitLabel(Game * game, const UnitType * unitType, int y, int ink)
{
    const auto & name = unitType->name;

    for (size_t p = 0; name.at(p) != 0;)
    {
        size_t end = p;
        size_t word = p;
        int width = 0;

        while (name.at(end) != 0)
        {
            const std::array<char, 2> glyph{name.at(end), 0};
            width += textWidth(game->font.asFile(), glyph.data());

            if ((width > deployment_layout::rowWidth) && (end > p))
            {
                if ((name.at(end) != ' ') && (word != p))
                {
                    end = word;
                }

                break;
            }

            if (name.at(end++) == ' ')
            {
                word = end;
            }
        }

        std::array<char, sizeof unitType->name> line{};
        memcpy(line.data(), &name.at(p), end - p);
        line.at(end - p) = 0;
        centreText(&game->surface, game->session.view.small_font.asFile(), deployment_layout::unitCentre, y, line.data(), ink);
        p = end + strspn(&name.at(end), " ");
        y += deployment_layout::lineSpacing;
    }
}

void drawList(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    const bool hover = session->view.deploymentFocus == deploymentListFocus;
    const int light = hover ? 0x5248 : 0x3da6;
    const int dark = hover ? 0x3da6 : 0x5248;
    fill(out,
         Rect{
             .x = viewport::mapLeft,
             .y = deployment_layout::frameTop,
             .w = deployment_layout::frameWidth,
             .h = deployment_layout::frameHeight,
         },
         light);
    fill(out,
         Rect{.x = deployment_layout::listX, .y = deployment_layout::listBottom, .w = deployment_layout::innerWidth, .h = 1},
         dark);
    fill(out,
         Rect{.x = deployment_layout::listRight, .y = deployment_layout::listY, .w = 1, .h = deployment_layout::innerHeight},
         dark);
    fill(out, Rect{.x = viewport::mapLeft, .y = deployment_layout::listBottom, .w = 1, .h = 1}, palette::bevelCorner);
    fill(out, Rect{.x = deployment_layout::listRight, .y = deployment_layout::frameTop, .w = 1, .h = 1}, palette::bevelCorner);

    for (int i = 0; i < 3; i++)
    {
        const int y = 190 + (i * 33);
        const int id = rowUnit(session, session->view.first_row + i);

        if (id < 0)
        {
            fill(out,
                 Rect{
                     .x = deployment_layout::listX,
                     .y = y,
                     .w = deployment_layout::rowWidth,
                     .h = deployment_layout::rowHeight,
                 },
                 palette::paper);
            continue;
        }

        fill(out,
             Rect{.x = deployment_layout::listX, .y = y, .w = deployment_layout::rowWidth, .h = deployment_layout::rowHeight},
             deployment_layout::selection);
        fill(out, Rect{.x = deployment_layout::listX, .y = y, .w = deployment_layout::rowWidth, .h = 1}, palette::highlight);
        fill(out,
             Rect{.x = deployment_layout::listX, .y = y + deployment_layout::rowEdge, .w = deployment_layout::rowWidth, .h = 1},
             palette::dim);
        const Unit * unit = &session->units.at(id);
        const int ink = id == session->selected ? 0x738e : 0x7fff;

        if (session->moveInFormation)
        {
            std::array<char, deployment_layout::labelBytes> label{};
            text::write(label, "Detachment %d", session->armies.at(unit->armyIndex).detachmentSlots.at(unit->detachment));
            centreText(out,
                       session->view.small_font.asFile(),
                       deployment_layout::labelX,
                       y + deployment_layout::firstLine,
                       label.data(),
                       ink);
            centreText(out,
                       session->view.small_font.asFile(),
                       deployment_layout::labelX,
                       y + deployment_layout::secondLine,
                       unit->unitType->name.data(),
                       ink);
        }
        else
        {
            Image icon = game->unit_icons.asImage();
            icon.frames = icon.height / deployment_layout::iconSide;
            icon.height = deployment_layout::iconSide;
            blit(out,
                 &icon,
                 art::iconIndex(unit->unitType->icon),
                 deployment_layout::iconX,
                 y + deployment_layout::iconTop,
                 true);
            drawUnitLabel(game, unit->unitType, y + deployment_layout::nameTop, ink);
        }
    }

    fill(out,
         Rect{
             .x = deployment_layout::scrollX,
             .y = deployment_layout::scrollY,
             .w = deployment_layout::trackWidth,
             .h = deployment_layout::trackHeight,
         },
         palette::paper);
    fill(out,
         Rect{.x = deployment_layout::trackEdge, .y = deployment_layout::scrollY, .w = 1, .h = deployment_layout::borderHeight},
         dark);
    fill(out,
         Rect{.x = deployment_layout::scrollX, .y = deployment_layout::trackBottom, .w = deployment_layout::trackWidth, .h = 1},
         dark);
    fill(out, Rect{.x = deployment_layout::trackEdge, .y = deployment_layout::listY, .w = 1, .h = 1}, palette::bevelCorner);
    fill(
        out, Rect{.x = deployment_layout::leftEdge, .y = deployment_layout::trackBottom, .w = 1, .h = 1}, palette::bevelCorner);
    const auto list = deploymentList(session);
    scroll_bar::draw(*game, session->view.scroll, deployment_layout::bar, list.row, list.count, hover);
}

} // namespace

void drawHint(Game * game)
{
    std::array<char, sizeof game->notice> text{};
    strcpy(text.data(), game->notice.data());
    fill(&game->surface,
         Rect{
             .x = deployment_layout::hintX,
             .y = deployment_layout::hintY,
             .w = deployment_layout::hintWidth,
             .h = deployment_layout::hintHeight,
         },
         palette::paper);
    size_t start = 0;

    for (int i = 0; (i < 2) && (text.at(start) != 0); i++)
    {
        size_t end = start;
        size_t space = text.size();
        int pixels = 0;

        while ((text.at(end) != 0) && (text.at(end) != '\r') && (text.at(end) != '\n'))
        {
            std::array<char, 2> glyph = {{text.at(end), 0}};
            pixels += textWidth(game->font.asFile(), glyph.data());

            if (pixels > deployment_layout::hintWidth)
            {
                if ((text.at(end) != ' ') && (space != text.size()))
                {
                    end = space;
                }

                break;
            }

            if (text.at(end) == ' ')
            {
                space = end;
            }

            end++;
        }

        const char next = text.at(end);
        text.at(end) = 0;
        paintText(&game->surface,
                  game->font.asFile(),
                  &text.at(start),
                  deployment_layout::hintX,
                  deployment_layout::hintY + (i * deployment_layout::linePitch),
                  palette::light);

        if (next == 0)
        {
            break;
        }

        text.at(end) = next;
        start = end + strspn(&text.at(end), " \r\n");
    }
}

void drawDeployment(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    blit(out, &session->view.setup, 0, 0, 0, false);
    drawTerrain(out, &session->map, session->left, session->top, session->zoom, game->options.grid != 0, game->font.asFile());
    drawSprites(game);
    drawList(game);
    const int active = deployment_id::north + board::facing(session->units.at(session->selected).position.facing);
    // Controls lose their highlight behind the deployment area warning.
    const int hover = game->screen == Screen::DeploymentAreaLimit ? 0 : session->view.deploymentFocus;
    const Button * front = nullptr;

    for (int i = 0; i < deployment_layout::controlCount; i++)
    {
        Button * button = &session->view.controls.at(i);
        const int id = button->command;
        int frame = game->pressed == id ? 2 : static_cast<int>(hover == id);

        if (id == deployment_id::widthButton)
        {
            frame += 3 * (session->lineFormation - 1);
        }

        if ((id == active) || ((id == deployment_id::detachment) && session->moveInFormation))
        {
            frame += 3;
        }

        if ((id == deployment_id::objective) && ((session->flags & session_flag::quickBattle) == 0))
        {
            frame = 3;
        }

        blit(out, &button->art, frame, button->rect.x, button->rect.y, true);

        if (((id == session->view.facing_dial_front) && (id == active)) ||
            ((id == hover) && (id != active) && (id >= deployment_id::north) &&
             (id < deployment_id::north + board::directions)))
        {
            front = button;
        }
    }

    if (front != nullptr)
    {
        const int frame = game->pressed == front->command ? 2 : static_cast<int>(hover == front->command);
        blit(out, &front->art, frame + (3 * static_cast<int>(front->command == active)), front->rect.x, front->rect.y, true);
    }

    if (session->show_hint || ((*game->notice.data()) != 0))
    {
        drawHint(game);
    }
}

namespace
{

int bounded(int n, int limit)
{
    if ((n < 0) || (limit < 0))
    {
        return 0;
    }

    return n > limit ? limit : n;
}

} // namespace

void centreView(Session * session, int x, int y)
{
    session->left = x - (((session->map.viewWidth() / (4 * session->zoom)) + 1) / 2);
    session->top = y - (deployment_layout::halfRows / session->zoom);
}

void boundView(Session * session)
{
    session->left = bounded(session->left, session->map.width - (session->map.viewWidth() / (4 * session->zoom)) - 1);
    session->top =
        bounded(session->top, session->map.height - deployment_layout::mapMargin - (deployment_layout::rows / session->zoom));
}

void zoomView(Session * session, bool closer)
{
    const int old = session->zoom;

    if (closer && (old < board::fullZoom))
    {
        session->zoom *= 2;
    }

    if (!closer && (old > 2))
    {
        session->zoom /= 2;
    }

    centreView(session,
               session->left + (((session->map.viewWidth() / (4 * old)) + 1) / 2),
               session->top + (deployment_layout::halfRows / old));
}

namespace
{

std::span<Unit> placedTogether(Session & session)
{
    const auto units = std::span{session.units}.first(static_cast<size_t>(session.count)).subspan(session.selected);
    const Unit & first = units.front();
    const auto end = std::ranges::find_if(units, [&first](const Unit & unit) { return !sameDetachment(unit, first); });
    return session.moveInFormation ? std::span{units.begin(), end} : units.first(1);
}

void move(Game * game, int x, int y, int facing)
{
    Session * session = &game->session;
    const auto units = placedTogether(*session);
    std::array<int, record_size::unitsPerCard> facings{};
    std::ranges::transform(units, facings.begin(), [](const Unit & unit) { return board::facing(unit.position.facing); });

    if (!placeSelected(*session, x, y, facing))
    {
        strcpy(game->notice.data(), "Cannot deploy here.");
        session->cursor = deployment_layout::blockedCursor;
        return;
    }

    // In formation, rotating a squad sets its member offsets twice.
    for (size_t i = 0; session->moveInFormation && (i < units.size()); i++)
    {
        if (facings.at(i) != facing)
        {
            positionSquadMembers(*game, units.subspan(i).front());
        }
    }

    for (Unit & unit : units)
    {
        positionSquadMembers(*game, unit);
    }
}

} // namespace

/* Each cleared marker starts an independent exit animation. A frozen deployment clock can
   leave several pending when battle opens. */
void clearMarker(Game * game)
{
    Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    int i = session->departures_count;

    if (i == board::detachmentSlots)
    {
        memmove(session->departures.data(),
                &session->departures.at(1),
                sizeof session->departures - sizeof session->departures.front());
        i--;
    }

    session->departures.at(i).at = unit->position;
    session->departures.at(i).unitIndex = session->selected;
    session->departures.at(i).age = -1;
    session->departures_count = i + 1;
}

namespace
{

void resetDeploymentMarker(Game * g, Session * session)
{
    session->view.facing_dial_front = 0;

    if (!session->moveInFormation)
    {
        clearMarker(g);
    }

    session->moveInFormation = !session->moveInFormation;
    session->view.first_row = 0;

    while ((session->selected != 0) && (session->units.at(session->selected - 1).armyIndex == session->viewer) &&
           (session->units.at(session->selected - 1).detachment == session->units.at(session->selected).detachment))
    {
        session->selected--;
    }
}

void toggleEntrench(Game & game)
{
    auto & session = game.session;
    const auto & selected = session.units.at(session.selected);

    if (squadSize(*selected.unitType) != board::squadMembers)
    {
        return;
    }

    const auto group = [&](const Unit & unit)
    {
        return ((&unit == &selected) || (session.moveInFormation && sameDetachment(unit, selected))) &&
               (squadSize(*unit.unitType) == board::squadMembers);
    };
    const auto units = std::span{session.units}.first(session.count);
    const bool clear = std::ranges::any_of(units, [&](const Unit & unit) { return group(unit) && unit.entrenched; });

    for (auto & unit : units)
    {
        if (!group(unit))
        {
            continue;
        }

        if (!clear && !canEntrench(session.map, unit.position.x, unit.position.y))
        {
            constexpr int hardGround = 0x2750;
            message(resource(session.view.messages.asFile(), "MouseMess"), hardGround, game.notice.data(), sizeof game.notice);
            session.show_hint = true;
            continue;
        }

        unit.entrenched = !clear;
        positionSquadMembers(game, unit);
    }
}

bool needsObjective(const Session & session)
{
    if ((session.flags & session_flag::quickBattle) == 0)
    {
        return false;
    }

    // Allies who deployed earlier have placed their own share.
    int required = 0;

    for (int armyIndex = 0; armyIndex <= session.viewer; armyIndex++)
    {
        constexpr int moralePerMarker = 2000;
        const int share = (session.armies.at(armyIndex).moraleScore + (moralePerMarker / 2)) / moralePerMarker;
        required += hostile(session, armyIndex, session.viewer) ? 0 : std::max(1, share);
    }

    const auto owners = std::span{session.objectiveOwner}.first(session.quickBattleRegion.objectiveCount);
    return std::ranges::count(owners, session.armies.at(session.viewer).armyType - army_type::imperial) < required;
}

void toggleTransport(Session & session, const Unit & selected)
{
    constexpr int embarkingCursor = 7;

    if ((squadSize(*selected.unitType) == board::squadMembers) && !selected.transportId)
    {
        session.view.loadingTransport = !session.view.loadingTransport;
        session.cursor = session.view.loadingTransport ? embarkingCursor : 0;
    }
    else if ((selected.unitType->flags & unit_type_flag::transport) != 0U)
    {
        disembark(session, selected);
    }
}

bool warnDeploymentAreaLimit(Game & game)
{
    constexpr int limitMessage = 5002;
    auto & warning = game.session.view.deploymentAreaWarning;
    Asset strings;

    if (!readAsset(game.root, "globstr.res", &strings) ||
        !message(resource(strings.asFile(), "Strings"), limitMessage, warning.data(), warning.size()) ||
        !layoutPrompt(&game, warning.data()))
    {
        return false;
    }

    auto & answer = game.answers.front().rect;
    answer.x = (canvas::width - answer.w) / 2;
    game.focus = game.pressed = 0;
    game.screen = Screen::DeploymentAreaLimit;
    return true;
}

void finishDeployment(Game * game)
{
    auto & session = game->session;
    session.view.loadingTransport = session.view.placingObjective = false;

    if (!withinDeploymentAreaLimits(session, session.viewer))
    {
        if (!warnDeploymentAreaLimit(*game))
        {
            strcpy(game->notice.data(), "Too many resource points in one deployment area.");
        }

        return;
    }

    if ((session.flags & session_flag::quickBattle) == 0)
    {
        if (!startBattle(game))
        {
            strcpy(game->notice.data(), "Cannot start battle. Check deployment and game data.");
        }
    }
    else if (!prepareArmies(*game, session.viewer + 1))
    {
        closeSetup(game);
        endSession(game);
        game->hover = -1;
        strcpy(game->notice.data(), "Cannot prepare the next army or its battle resources.");
    }
}

void command(Game * g, int id)
{
    clickSound(g);
    Session * session = &g->session;
    const Unit & selected = session->units.at(session->selected);
    const Position selectedPosition = selected.position;

    if ((id >= deployment_id::north) && (id < deployment_id::north + board::directions))
    {
        session->view.facing_dial_front = 0;
        session->deploymentFacing = id - deployment_id::north;

        if (!session->moveInFormation)
        {
            positionSquadMembers(*g, session->units.at(session->selected));
        }

        move(g, selectedPosition.x, selectedPosition.y, session->deploymentFacing);
    }
    else if (id == deployment_id::entrench)
    {
        toggleEntrench(*g);
    }
    else if (id == deployment_id::transport)
    {
        session->view.placingObjective = false;
        toggleTransport(*session, selected);
    }
    else if (id == deployment_id::objective)
    {
        session->view.placingObjective = needsObjective(*session);

        if (session->view.placingObjective)
        {
            session->view.loadingTransport = false;
        }
    }
    else if (id == deployment_id::detachment)
    {
        resetDeploymentMarker(g, session);
    }
    else if (id == deployment_id::widthButton)
    {
        session->lineFormation = (session->lineFormation % 3) + 1;

        if (session->moveInFormation)
        {
            move(g, selectedPosition.x, selectedPosition.y, board::facing(selectedPosition.facing));
        }
    }
    else if (id == deployment_id::centre)
    {
        centreView(session, selectedPosition.x, selectedPosition.y);
    }
    else if (id == deployment_id::codexButton)
    {
        codex::openFromMap(*g, session->units.at(session->selected).unitType);
    }
    else if ((id == deployment_id::zoomIn) || (id == deployment_id::zoomOut))
    {
        zoomView(session, id == deployment_id::zoomIn);
    }
    else if (id == deployment_id::finish)
    {
        finishDeployment(g);
    }
    else if (id != 0)
    {
        strcpy(g->notice.data(), "This command is not ported yet.");
    }
}

void point(Game * game, int x, int y, bool click)
{
    Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    const Tile * tile = mapTile(session->map, x, y);

    if (tile == nullptr)
    {
        return;
    }

    if (!click && (x == game->last_column) && (y == game->last_row))
    {
        return;
    }

    game->last_column = x;
    game->last_row = y;
    session->show_hint = true;

    if (!canPlace(*session, x, y))
    {
        session->cursor = deployment_layout::blockedCursor;
        message(resource(session->view.messages.asFile(), "MouseMess"),
                tile->outside ? deployment_layout::outsideMessage : deployment_layout::blockedMessage,
                game->notice.data(),
                sizeof game->notice);
        return;
    }

    session->cursor = session->moveInFormation ? 2 : 1;
    std::array<char, deployment_layout::terrainBytes> label{};

    if (message(resource(session->view.messages.asFile(), "MouseMess"),
                deployment_layout::firstTerrain + board::terrainKind(tile->terrain),
                label.data(),
                sizeof label))
    {
        text::write(game->notice, "Move %s to %d, %d (%s terrain)", unit->unitType->name.data(), x, y, label.data());
    }

    if (click)
    {
        move(game, x, y, board::facing(unit->position.facing));
    }
}

void selectUnit(Session * session, int index)
{
    session->selected = index;
    int row = 0;

    while ((session->selected != 0) && (session->units.at(session->selected - 1).armyIndex == session->viewer) &&
           (session->units.at(session->selected - 1).detachment == session->units.at(index).detachment))
    {
        session->selected--;
        row++;
    }

    if (session->moveInFormation)
    {
        session->view.first_row = 0;
    }
    else
    {
        session->selected = index;

        session->view.first_row = std::min(row, session->view.first_row);

        if (row >= session->view.first_row + 3)
        {
            session->view.first_row = row - 2;
        }
    }
}

void controlHint(Game * game, int id)
{
    const Session * session = &game->session;

    if (id == deployment_id::detachment)
    {
        id += static_cast<int>(session->moveInFormation);
    }

    if (id == deployment_id::widthButton)
    {
        id += session->lineFormation - 1;
    }

    if (id == deployment_id::objective)
    {
        id = deployment_layout::extraHint;
    }

    if (!message(resource(session->view.messages.asFile(), "MouseMess"), id, game->notice.data(), sizeof game->notice))
    {
        game->notice.front() = 0;
        return;
    }

    if ((id >= deployment_id::north) && (id < deployment_id::north + board::directions))
    {
        char * placeholder = strstr(game->notice.data(), "%s");

        if (placeholder == nullptr)
        {
            return;
        }

        const char * name = session->units.at(session->selected).unitType->name.data();
        const size_t n = strlen(name);

        if (strlen(game->notice.data()) + n - 2 >= sizeof game->notice)
        {
            return;
        }

        const size_t offset = placeholder - game->notice.data();
        const auto * suffix = &game->notice.at(offset + 2);
        memmove(&game->notice.at(offset + n), suffix, strlen(suffix) + 1);
        std::copy_n(name, n, placeholder);
    }
}

} // namespace

namespace
{

void hoverDeployment(Game * game, Input input, Session * s, int x, int y, int id)
{
    const bool list = (x >= 490) && (x < 630) && (y >= 189) && (y < 290);

    if ((x >= viewport::width) || (y >= viewport::height))
    {
        s->cursor = 0;
        game->last_column = game->last_row = -1;

        if (input.type == EventType::Move)
        {
            s->show_hint = true;
            const bool cornerMap = (x >= 490) && (x < 630) && (y >= 10) && (y < 150);
            constexpr int listHint = 120;
            constexpr int cornerMapHint = 1020;
            const int mapHint = cornerMap ? cornerMapHint : id;
            controlHint(game, list ? listHint + static_cast<int>(s->moveInFormation) : mapHint);
        }
    }

    if (input.type == EventType::Down)
    {
        game->pressed = id;
    }
}

void pressDeployment(Game * game, int id)
{
    if ((id != 0) && (id == game->pressed))
    {
        command(game, id);

        if ((id == deployment_id::detachment) || (id == deployment_id::widthButton))
        {
            controlHint(game, id);
        }
    }
}

void inspectDeploymentUnit(Game * game, Input input, Session * s, const SpritePixel * picked)
{
    const int index = picked->owner - 1;
    const Unit * unit = &s->units.at(index);
    game->last_column = game->last_row = -1;
    s->cursor = 0;
    text::write(game->notice,
                "Select %s, Company A, Detachment %d",
                unit->unitType->name.data(),
                s->armies.at(unit->armyIndex).detachmentSlots.at(unit->detachment));

    if ((input.type == EventType::Down) && (index != s->selected))
    {
        clearMarker(game);
        selectUnit(s, index);
    }
}

void selectDeploymentIndex(Game & game, int row)
{
    auto & session = game.session;
    const int index = rowUnit(&session, row);

    if ((index >= 0) && (index != session.selected))
    {
        const int first = session.view.first_row;
        clearMarker(&game);
        selectUnit(&session, index);
        session.view.first_row = std::clamp(first, row - 2, row);
        followUnit(&game, &session.units.at(session.selected), false);
    }
}

void selectDeploymentRow(Game * game, const Session * s, int x, int y)
{
    if (x >= deployment_layout::scrollX)
    {
        const auto list = deploymentList(s);
        scroll_bar::press(*game, deployment_layout::bar, list.row, list.count, 3, selectDeploymentIndex);
    }
    else
    {
        selectDeploymentIndex(*game, ((y - deployment_layout::listY) / deployment_layout::rowHeight) + s->view.first_row);
    }
}

/* The list starts with the focus. Empty panel pixels and the corner map leave it on the last
   control under the cursor. */
void updateFocus(Session & session, int x, int y, int button)
{
    const bool list = (x >= viewport::mapLeft) && (x < viewport::mapLeft + deployment_layout::frameWidth) &&
                      (y >= deployment_layout::frameTop) && (y < deployment_layout::frameTop + deployment_layout::frameHeight);
    const bool map = (x < viewport::width) && (y < viewport::height);

    if (list || map || (button != 0))
    {
        session.view.deploymentFocus = list ? deploymentListFocus : button;
    }
}

bool useDeploymentTool(Session & session, Input input, const SpritePixel * picked)
{
    if ((input.x >= viewport::width) || (input.y >= viewport::height))
    {
        return false;
    }

    if (session.view.loadingTransport)
    {
        if (input.type == EventType::Down)
        {
            session.view.loadingTransport = false;
            session.cursor = 0;

            if (picked != nullptr)
            {
                std::ignore = embark(session, session.units.at(session.selected), session.units.at(picked->owner - 1));
            }
        }

        return true;
    }

    if (!session.view.placingObjective || (input.type != EventType::Down))
    {
        return false;
    }

    int column{};
    int row{};
    auto & region = session.quickBattleRegion;

    if (pickTile(&session.map, session.left, session.top, session.zoom, input.x, input.y, &column, &row))
    {
        const auto * tile = mapTile(session.map, column, row);

        if ((tile != nullptr) && !tile->outside && (region.objectiveCount < region.objectives.size()))
        {
            const auto index = region.objectiveCount++;
            region.objectives.at(index).front() = column;
            region.objectives.at(index).at(1) = row;
            session.objectiveOwner.at(index) = session.armies.at(session.viewer).armyType - army_type::imperial;
            session.view.placingObjective = false;
        }
    }

    return true;
}

} // namespace

void map_input::rotateDeployment(Game & game, int facing)
{
    command(&game, deployment_id::north + facing);
}

void deploymentInput(Game * game, Input input)
{
    Session * s = &game->session;

    if ((input.type == EventType::Quit) ||
        ((input.type == EventType::Key) && ((input.key == key_code::escape) || (input.key == key_code::backspace))))
    {
        game->pressed = game->focus = 0;

        if (layoutPrompt(game, s->view.leave.data()))
        {
            game->screen = Screen::Leave;
        }

        return;
    }

    if (input.type == EventType::Key)
    {
        switch (input.key)
        {
            case key_code::enter:
                clickSound(game);
                break;

            case 'b':
                command(game, deployment_id::transport);
                break;

            case 'e':
                command(game, deployment_id::entrench);
                break;

            case 'h':
                command(game, deployment_id::codexButton);
                break;

            case 'o':
                command(game, deployment_id::objective);
                break;

            case 'g':
                game->options.grid = static_cast<int>(game->options.grid == 0);
                break;

            case 'c':
                command(game, deployment_id::centre);
                break;

            case 'd':
                s->view.facing_dial_front =
                    buttonAt(s->view.controls.data(), deployment_layout::controlCount, game->x, game->y);
                command(game, deployment_id::widthButton);
                break;

            case 'q':
                command(game, deployment_id::finish);
                break;

            case '-':
                command(game, deployment_id::zoomOut);
                break;

            case '=':
            case '+':
                command(game, deployment_id::zoomIn);
                break;

            default:
                break;
        }
    }
    else
    {
        const int prior = buttonAt(s->view.controls.data(), 18, game->x, game->y);
        const int x = game->x = input.x;
        const int y = game->y = input.y;
        const int id = buttonAt(s->view.controls.data(), 18, x, y);

        if ((id != prior) && (prior >= deployment_id::north) && (prior < deployment_id::north + board::directions))
        {
            s->view.facing_dial_front = prior;
        }

        updateFocus(*s, x, y, id);

        int column{};
        int row{};
        hoverDeployment(game, input, s, x, y, id);

        const SpritePixel * picked = pickUnit(s, x, y);

        if (input.type == EventType::Up)
        {
            pressDeployment(game, id);

            game->pressed = 0;
        }
        else if (useDeploymentTool(*s, input, picked))
        {
            return;
        }
        else if (picked != nullptr)
        {
            inspectDeploymentUnit(game, input, s, picked);
        }
        else if (pickTile(&s->map, s->left, s->top, s->zoom, x, y, &column, &row))
        {
            point(game, column, row, input.type == EventType::Down);
        }
        else if ((input.type == EventType::Down) && (x >= viewport::mapLeft) && (x < viewport::mapRight) &&
                 (y >= viewport::mapTop) && (y < viewport::mapBottom))
        {
            row = (y - viewport::mapTop) / 2;
            centreView(s, ((x - viewport::mapLeft) / 2) + 1 - binary::parity(row), row);
        }
        else if ((input.type == EventType::Down) && (x >= deployment_layout::listX) && (x < deployment_layout::listRight) &&
                 (y >= deployment_layout::listY) && (y < deployment_layout::listBottom))
        {
            selectDeploymentRow(game, s, x, y);
        }
    }

    /* Finish can release the map and clear the session on failure. */
    if ((game->screen == Screen::Deploy) || (game->screen == Screen::Battle))
    {
        boundView(s);
    }
}
