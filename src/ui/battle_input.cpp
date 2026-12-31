#include "battle_view/view.hpp"
#include "fl/battle/allowance.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/contact.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/music.hpp"
#include "fl/render/terrain.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/battle_view.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <tuple>
#include <utility>

namespace battle_input_layout
{

constexpr int titleMessage = 10016;
constexpr int selectionMessage = 0x274f;
constexpr int detachmentModeSelectionMessage = 0x271f;
constexpr int kustomForceFieldMessage = 10051;
constexpr int turnAnnouncementMessage = 10030;
constexpr int maximumPercent = 85;
constexpr int headerBytes = 20;
constexpr int dialogBytes = 10;
constexpr int buttonSize = 40;
constexpr int badgeWidth = 8;
constexpr int badgeHeight = 6;
constexpr int panelY = 190;
constexpr int panelBottom = 290;
constexpr int orderY = 274;
constexpr int footerY = 282;
constexpr int bankBottom = 76;
constexpr int bankHint = 0x2755;
constexpr int lockedHint = 0x2756;
constexpr int alternateHint = 0x2754;
constexpr int defaultHint = 0x2757;
constexpr int primaryBankHint = 0x271b;
constexpr int headerHeight = 12;
constexpr int nameOffset = 24;
constexpr int nameX = 514;
constexpr int unitHint = 0x271a;
constexpr int nameHint = 0x2758;
constexpr int footerOffset = 92;
constexpr int footerHint = 0x2752;
constexpr int orderOffset = 84;
constexpr int orderHint = 0x2753;
constexpr int reviewHint = 0x2742;
constexpr int statusHint = 0x2751;
constexpr int shiftCursor = 6;
constexpr int rangeHint = 0x2730;
constexpr int targetHint = 0x274d;
constexpr int fireCursor = 5;
constexpr int fireHint = 0x2735;
constexpr int shadowCursor = 11;
constexpr int targetCursor = 10;
constexpr int actionBlocked = 10061;
constexpr int moveBlocked = 10032;
constexpr int targetBlocked = 10036;
constexpr int embarkingCursor = 7;
constexpr int labelBytes = 40;
constexpr int firstTerrain = 11000;
constexpr int entrenchedHint = 10019;
constexpr int terrainCost = 8;
constexpr int embarkingHint = 0x272c;
constexpr int mapCommand = 1020;
constexpr int fireButtonHint = 3011;
constexpr int mapMs = 250;
constexpr int activityIntervalMs = 200;
constexpr int animationMs = 10;
constexpr int listMs = 1000;
constexpr int captionBytes = 96;
constexpr int scoreX = 592;
constexpr int scorePitch = 31;
constexpr int scoreRow = 11;
constexpr int remoteScoreRow = 10;
constexpr int scoreY = 163;
constexpr int ownerMessage = 10058;
constexpr int textX = 492;
constexpr int titleY = 191;
constexpr int nameY = 201;
constexpr int scoreMessage = 10057;
constexpr int scoreTitleY = 221;
constexpr int columnX = 554;
constexpr int columnPitch = 50;
constexpr int valueY = 240;
constexpr int totalY = 270;
constexpr int panelRight = 628;
constexpr int panelWidth = 138;
constexpr int panelHeight = 100;
constexpr int scoreLeft = 560;
constexpr int scoreTop = 162;
constexpr int scoreWidth = 64;
constexpr int scoreHeight = 24;
constexpr int secondLine = 227;
constexpr int detailY = 214;
constexpr int linePitch = 8;
constexpr int statusY = 266;
constexpr int iconSide = 20;
constexpr int activeSpeed = 0x5800;
constexpr int inactiveSpeed = 0x3800;

constexpr int noTransportError = 0x2727;
constexpr int transportFullError = 0x2728;
constexpr int tooFarError = 0x2729;
constexpr int tooTiredError = 0x272b;
constexpr int airStrikeUsedError = 0x273e;
constexpr int noFlyerError = 0x273f;
constexpr int airborneError = 0x2741;
constexpr int wrongGroundError = 0x2750;
constexpr int entrenchError = 0x2724;
constexpr int blockedCursor = 9;
constexpr int heightStep = 16;

} // namespace battle_input_layout

namespace battle_input_id
{

constexpr int zoomIn = 1030;
constexpr int zoomOut = 1040;
constexpr int north = 2000;
constexpr int fire = 3010;
constexpr int aim = 3020;
constexpr int transport = 3030;
constexpr int entrenchButton = 3040;
constexpr int markUnitDone = 3050;
constexpr int next = 3060;
constexpr int centre = 3080;
constexpr int detachment = 3100;
constexpr int panel = 3110;
constexpr int finish = 3120;
constexpr int codexButton = 3130;
constexpr int optionsButton = 3180;
constexpr int buildings = 3190;
constexpr int airStrike = 3200;
constexpr int speedButton = airStrike;
constexpr int rangeButton = 3210;
constexpr int undo = 3220;
constexpr int buttons = 26;

} // namespace battle_input_id

/* A word wrapping onto the next line leaves the preceding space in the first row's
   measured width. */
namespace
{

bool phaseMessages(const Game * game, BattleView & view)
{
    const Reader table = resource(game->session.view.messages.asFile(), "MouseMess");
    std::array<char, game_limits::messageBytes> text{};

    if (!message(table, battle_input_layout::titleMessage, text.data(), sizeof text) ||
        !message(table,
                 game->playMode != 0 ? battle_input_layout::detachmentModeSelectionMessage
                                     : battle_input_layout::selectionMessage,
                 view.detachmentDoneQuestion.data(),
                 sizeof view.detachmentDoneQuestion) ||
        !message(table,
                 battle_input_layout::kustomForceFieldMessage,
                 view.kustomForceFieldPrompt.data(),
                 sizeof view.kustomForceFieldPrompt) ||
        !message(table,
                 battle_input_layout::turnAnnouncementMessage,
                 view.turnAnnouncementFormat.data(),
                 sizeof view.turnAnnouncementFormat) ||
        (strncmp(view.turnAnnouncementFormat.data(), "%s", 2) != 0))
    {
        return false;
    }

    const char * turn = strchr(&view.turnAnnouncementFormat.at(2), '%');

    if ((turn == nullptr) || (strcmp(turn, "%d") != 0))
    {
        return false;
    }

    size_t used = 0;

    for (size_t line = 0; text.at(line) != 0;)
    {
        int width = 0;
        size_t end = line;
        size_t space = line;

        while (text.at(end) != 0)
        {
            const std::array<char, 2> glyph{text.at(end), 0};
            width += textWidth(game->font.asFile(), glyph.data());

            if (width > canvas::width * battle_input_layout::maximumPercent / board::percent)
            {
                if ((text.at(end) != ' ') && (space != line))
                {
                    end = space;
                }

                break;
            }

            if (text.at(end++) == ' ')
            {
                space = end;
            }
        }

        const size_t n = end - line;

        if ((n == 0U) || (used + n + static_cast<size_t>(text.at(end) != 0) >= sizeof view.end_question))
        {
            return false;
        }

        memcpy(&view.end_question.at(used), &text.at(line), n);
        used += n;

        if (text.at(end) != 0)
        {
            view.end_question.at(used++) = '\n';
        }

        line = end + strspn(&text.at(end), " ");
    }

    view.end_question.at(used) = 0;
    return used != 0;
}

bool loadPanelControls(const Game * game, BattleView & view, Reader & reader, bool ork)
{
    for (int i = 0; i < battle_input_id::buttons; i++)
    {
        if (i == 2)
        {
            for (int j = 0; j < battle_order::SetSpeed::fastest; j++)
            {
                if ((dword(&reader) != 1) || (dword(&reader) != static_cast<unsigned>(battle_input_id::speedButton + j + 1)))
                {
                    return false;
                }

                Rect * rect = &view.speeds.at(j);
                rect->x = binary::signedDword(&reader);
                rect->y = binary::signedDword(&reader);
                rect->w = binary::signedDword(&reader);
                rect->h = binary::signedDword(&reader);

                if ((static_cast<unsigned>(rect->x) >= canvas::width) || (static_cast<unsigned>(rect->y) >= canvas::height) ||
                    (static_cast<unsigned>(rect->w) > canvas::width) || (static_cast<unsigned>(rect->h) > canvas::height))
                {
                    return false;
                }

                take(&reader, battle_input_layout::headerBytes);
            }
        }

        Reader alternate = reader;

        if (!readButton(&view.buttons.at(i), game->root, &reader) ||
            (ork && !readBattleButton(&view.ork_buttons.at(i), game->root, &alternate, true)))
        {
            return false;
        }
    }

    return true;
}

bool controls(const Game * game)
{
    const Session * session = &game->session;
    BattleView & view = *session->battleView;
    Reader reader = resource(session->view.messages.asFile(), "Main");
    const bool ork =
        ((session->flags & session_flag::quickBattle) != 0) &&
        std::ranges::any_of(session->armies, [](const Army & army) { return army.human && (army.armyType == army_type::ork); });
    take(&reader, battle_input_layout::dialogBytes);

    if (word(&reader) != battle_input_id::buttons + battle_order::SetSpeed::fastest)
    {
        return false;
    }

    if (!loadPanelControls(game, view, reader, ork))
    {
        return false;
    }

    for (int i = 0; i < 2; i++)
    {
        Bitmap * art = &view.arrows.at(i).art;

        if (!imageLoad(game->root, (i != 0) ? "bin/left.img" : "bin/right.img", art, false) ||
            (art->width != battle_input_layout::buttonSize) || (art->height != battle_input_layout::buttonSize) ||
            (art->frames < 3))
        {
            return false;
        }
    }

    return imageLoad(game->root, "bin/grnvet.img", &view.badges, false) &&
           (view.badges.width == battle_input_layout::badgeWidth) && (view.badges.height == battle_input_layout::badgeHeight) &&
           (view.badges.frames == 4) && imageLoad(game->root, "tga/tactical.tga", &view.background, true) &&
           (!ork || imageLoad(game->root, "tga/ork_tact.tga", &view.ork_background, true));
}

} // namespace

void endBattle(Game * game)
{
    Battle * battle = game->session.battle.get();

    if (battle == nullptr)
    {
        return;
    }

    game->session.last_pending = battle->activity.code();

    for (int i = 0; i < game->session.count; i++)
    {
        stopMotionSound(game, &game->session.units.at(i));
    }

    battle->activityTimer.cancel();
    battle->animation.cancel();
    battle->music.cancel();
    audio::fadeMusic(*game);
    freeOptions(&game->session.battleView->optionsScreen);

    for (int i = 0; i < game->session.count; i++)
    {
        game->session.units.at(i).art = nullptr;
        game->session.units.at(i).timing = nullptr;
    }

    game->session.battle.reset();
    game->session.search.routeCosts = {};
    game->session.search.influence = {};
    game->session.battleView = std::make_unique<BattleView>();
}

namespace
{

int commandAt(const Game * game)
{
    if (game->session.map.fullWidth && (game->y < viewport::height))
    {
        return 0;
    }

    const BattleView & view = *game->session.battleView;

    for (int i = 0; i < battle_order::SetSpeed::fastest; i++)
    {
        const Rect rect = view.speeds.at(i);

        if ((game->x >= rect.x) && (game->x < rect.x + rect.w) && (game->y >= rect.y) && (game->y < rect.y + rect.h))
        {
            return battle_input_id::speedButton + i + 1;
        }
    }

    const bool ork = game->session.armies.at(game->session.viewer).armyType == army_type::ork;
    return buttonAt((ork ? view.ork_buttons : view.buttons).data(), battle_input_id::buttons, game->x, game->y);
}

} // namespace

bool map_input::deferBattleMotion(Game & game, Input input)
{
    constexpr int lowerHotspot = 290;
    const bool onMap =
        (input.x >= 0) && (input.x < game.session.map.viewWidth()) && (static_cast<unsigned>(input.y) < viewport::height);
    const bool onControls = (input.y >= lowerHotspot) && (input.x >= viewport::width);

    if ((input.type != EventType::Move) || (!onMap && !onControls))
    {
        return false;
    }

    BattleView & view = *game.session.battleView;
    const int previous = commandAt(&game);
    game.x = input.x;
    game.y = input.y;

    // Defer a new button's hint until the next hover poll, but keep the
    // lit frame when the cursor moves within the same button.
    if (onControls && (view.key_hover == 0) && (previous != commandAt(&game)))
    {
        view.key_hover = -1;
    }

    game.session.battleView->shifted = binary::masked(input.key, cursor_button::cursorShift) != 0;
    view.await_hover = true;
    return true;
}

bool panelHover(const Game * game)
{
    return !game->session.map.fullWidth && (game->session.review == 0) && (game->x >= viewport::mapLeft) &&
           (game->x < viewport::mapRight) && (game->y >= battle_input_layout::panelY) &&
           (game->y < battle_input_layout::panelBottom);
}

bool hoveringOverKustomForceField(const Game * game)
{
    const Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    return !session->map.fullWidth && (game->x >= viewport::mapLeft) && (game->x < viewport::mapRight) &&
           (game->y >= battle_input_layout::orderY) && (game->y < battle_input_layout::footerY) && (session->review == 0) &&
           ((unit->flags & unit_flag::multipleHits) != 0U) && (unit->unitType->shieldType == shield_type::kustomForceField);
}

/* Key the last corner map tile by both view and cursor pixels. Following a shot can pan the
   map beneath a stationary cursor. */
namespace
{

bool battleTile(const Session * session, int x, int y, int * column, int * row)
{
    BattleView & view = *session->battleView;

    if (!view.picked || (view.pick_x != x) || (view.pick_y != y))
    {
        view.picked =
            pickTile(&session->map, session->left, session->top, session->zoom, x, y, &view.pickedColumn, &view.pickedRow);

        if (!view.picked)
        {
            return false;
        }

        view.pick_x = x;
        view.pick_y = y;
    }

    *column = view.pickedColumn;
    *row = view.pickedRow;
    return true;
}

bool selectedRound(const Unit & unit, int row)
{
    const bool alternate = (unit.flags & unit_flag::alternateWeaponSlot) != 0U;
    return alternate == (row != unit.unitType->lastBankStarts.front());
}

int panelWeaponRow(Game & game, int y, bool click)
{
    const Session * session = &game.session;
    const Unit * unit = &session->units.at(session->selected);

    if (y >= battle_input_layout::bankBottom)
    {
        if ((unit->flags & unit_flag::multipleHits) != 0U)
        {
            return battle_input_layout::bankHint;
        }

        if ((unit->flags & unit_flag::squad) != 0U)
        {
            return battle_input_layout::lockedHint;
        }

        return ((unit->flags & unit_flag::flyer) != 0U) ? battle_input_layout::alternateHint : battle_input_layout::defaultHint;
    }

    const UnitType * unitType = unit->unitType;
    const int row = (y - 24) / 8;

    if (std::cmp_greater_equal(row, unitType->count))
    {
        return 0;
    }

    const std::array<int, 4> first{0, unitType->split, unitType->lastBankStarts.front(), unitType->lastBankStarts.at(1)};
    int bank = weapon_bank::tertiary;

    while ((bank > weapon_bank::primary) && ((first.at(bank) == 0) || (row < first.at(bank))))
    {
        bank--;
    }

    if ((bank == weapon_bank::primary) && (unitType->weapons.at(row) == -2))
    {
        return 0;
    }

    if (click && ((bank == weapon_bank::oneShot) || (bank != session->battle->bank)))
    {
        if ((bank == weapon_bank::oneShot) && !selectedRound(*unit, row))
        {
            std::ignore = submit(game, battle_order::SwitchWeaponSlot{.unitIndex = session->selected});
        }

        std::ignore = submit(game, battle_order::SelectBank{.bank = bank});
        previewWeaponBank(&game, unit);

        if (session->battle->rangeOverlay == range_overlay::fieldOfFire)
        {
            showRange(game);
        }
    }

    return battle_input_layout::primaryBankHint + bank;
}

/* Each weapon row belongs to the last bank starting at or before it. Re-selecting the
   One Shot bank can change its active weapon slot. */
int panelRow(Game & game, int x, int y, bool click)
{
    const Session * session = &game.session;
    const Unit * unit = &session->units.at(session->selected);

    if ((y < battle_input_layout::headerHeight) || ((y < battle_input_layout::nameOffset) && (x < battle_input_layout::nameX)))
    {
        return battle_input_layout::unitHint;
    }

    if (y < battle_input_layout::nameOffset)
    {
        return battle_input_layout::nameHint;
    }

    if (y >= battle_input_layout::footerOffset)
    {
        return battle_input_layout::footerHint;
    }

    if (y >= battle_input_layout::orderOffset)
    {
        if ((unit->flags & unit_flag::multipleHits) == 0U)
        {
            return battle_input_layout::orderHint;
        }

        return unit->unitType->shieldType == shield_type::kustomForceField ? battle_input_layout::reviewHint
                                                                           : battle_input_layout::statusHint;
    }

    return panelWeaponRow(game, y, click);
}

/* A damageable building is an implicit ground target. Shift requests the same order on
   empty terrain. Range uses the first weapon slot. */
bool tileHint(Game * game, int x, int y, Reader text)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const Unit * unit = &session->units.at(session->selected);

    if ((session->review != 0) || battle->noSelection || (unit->shotsRemaining == 0))
    {
        return false;
    }

    const WeaponBank profile = weaponBank(*unit, battle->bank);

    if (!profile.indirect || (profile.bank != battle->bank))
    {
        return false;
    }

    const Weapon * weapon = unitWeapon(*unit, profile.first);

    if (weapon == nullptr)
    {
        return false;
    }

    const bool building = findDamageable(session->map, x, y) != nullptr;

    if (!building && !session->battleView->shifted)
    {
        return false;
    }

    const int d = staggeredDistance(unit->position.x, unit->position.y, x, y);

    if (!weaponReaches(*weapon, d))
    {
        session->cursor = battle_input_layout::shiftCursor;
        message(text,
                std::cmp_greater(d, weapon->range) ? battle_input_layout::rangeHint : battle_input_layout::targetHint,
                game->notice.data(),
                sizeof game->notice);
    }
    else
    {
        session->cursor = battle_input_layout::fireCursor;

        if (building)
        {
            message(text, battle_input_layout::fireHint, game->notice.data(), sizeof game->notice);
        }
        else
        {
            text::write(game->notice, "Fire at location %d, %d", x, y);
        }
    }

    return true;
}

bool hintUnit(Game * game, Session * session, const Unit * unit, const Reader & text, const SpritePixel * picked)
{
    const Unit * hit = &session->units.at(picked->owner - 1);

    if ((hit == unit) && ((unit->flags & unit_flag::flyer) != 0U))
    {
        session->cursor = picked->shadow ? battle_input_layout::shadowCursor : battle_input_layout::targetCursor;
        return true;
    }

    if ((hit->armyIndex != session->viewer) && (unit->armyIndex == session->viewer) && (session->review == 0))
    {
        const bool contact = inContact(*unit, *hit);

        if (contact ||
            (session->battleView->shifted && (unit->movementPoints != 0) && ((unit->flags & unit_flag::strikeCraft) == 0U)))
        {
            session->cursor = 3;
            text::write(game->notice,
                        "%sMelee %s at %+d vs %+d (+%dx bonus for previous attacks.)",
                        contact ? "" : "Move to ",
                        hit->unitType->name.data(),
                        closeCombatRating(*unit).score,
                        closeCombatRating(*hit).score,
                        hit->engagements);
            return true;
        }

        const WeaponBank profile = weaponBank(*unit, session->battle->bank);

        if (profile.end <= profile.first)
        {
            return true;
        }

        const int distance = staggeredDistance(unit->position.x, unit->position.y, hit->position.x, hit->position.y);
        int reason = 0;

        if (distance < profile.minimum)
        {
            reason = battle_input_layout::actionBlocked;
        }
        else if (distance > profile.maximum)
        {
            reason = battle_input_layout::moveBlocked;
        }
        else if (!profile.indirect && !hasLineOfSight(session->map, *unit, *hit))
        {
            reason = battle_input_layout::targetBlocked;
        }

        if (reason != 0)
        {
            message(text, reason, game->notice.data(), sizeof game->notice);
            session->cursor = battle_input_layout::shiftCursor;
        }
        else
        {
            text::write(game->notice,
                        "Fire %s at %s (%d%% chance of hit)",
                        unit->unitType->name.data(),
                        hit->unitType->name.data(),
                        hitChance(*session, *unit, *hit, profile.first));
            session->cursor = battle_input_layout::fireCursor;
        }

        return true;
    }

    if (session->battleView->embarking)
    {
        session->cursor = battle_input_layout::embarkingCursor;
    }

    text::write(game->notice,
                "Select %s, Company %c, Detachment %d",
                hit->unitType->name.data(),
                'A' + session->armies.at(hit->armyIndex).company.at(hit->detachment),
                session->armies.at(hit->armyIndex).detachmentSlots.at(hit->detachment));

    return false;
}

bool hintTile(Game * game, Session * session, const Unit * unit, int column, int row, const Reader & text)
{
    if (tileHint(game, column, row, text))
    {
        return true;
    }

    if (unit->entrenched)
    {
        message(text, battle_input_layout::entrenchedHint, game->notice.data(), sizeof game->notice);
        return true;
    }

    const Tile * tile = mapTile(session->map, column, row);
    std::array<char, battle_input_layout::labelBytes> label{};

    if (unit->movementPoints == 0)
    {
        if (message(text, battle_input_layout::firstTerrain + board::terrainKind(tile->terrain), label.data(), sizeof label))
        {
            text::write(game->notice, "(%d, %d) - Terrain type: %s", column, row, label.data());
        }

        return true;
    }

    const int moveCursor = session->moveInFormation ? 2 : 1;
    session->cursor = !withinMovement(*session, column, row) ? battle_input_layout::terrainCost : moveCursor;

    if (message(text, battle_input_layout::firstTerrain + board::terrainKind(tile->terrain), label.data(), sizeof label))
    {
        text::write(game->notice, "Move %s to %d, %d (%s terrain)", unit->unitType->name.data(), column, row, label.data());
    }

    return false;
}

void adjustHint(Session * session, int & id)
{
    if (id == battle_input_id::detachment)
    {
        id += static_cast<int>(session->moveInFormation);
    }

    if (id == battle_input_id::rangeButton)
    {
        id += session->battle->rangeOverlay;
    }
}

void hint(Game * game)
{
    Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    const int x = game->x;
    const int y = game->y;
    int column{};
    int row{};
    session->battleView->hide_hint = false;
    session->battleView->await_hover = false;
    session->battleView->rejectedOrderHint = false;
    session->cursor = 0;
    game->notice.front() = 0;
    const Reader text = resource(session->view.messages.asFile(), "MouseMess");

    if (panelHover(game))
    {
        const int id = panelRow(*game, x, y - 190, false);

        if (id != 0)
        {
            message(text, id, game->notice.data(), sizeof game->notice);
        }

        return;
    }

    const SpritePixel * picked = pickUnit(session, x, y);

    if (picked != nullptr)
    {
        if (hintUnit(game, session, unit, text, picked))
        {
            return;
        }
    }
    else if ((x < session->map.viewWidth()) && (y < viewport::height) && session->battleView->embarking)
    {
        session->cursor = battle_input_layout::embarkingCursor;
        message(text, battle_input_layout::embarkingHint, game->notice.data(), sizeof game->notice);
    }
    else if (session->restored && !session->painted && (x < session->map.viewWidth()) && (y < viewport::height))
    {
        // The units aren't drawn yet, so look again with the next tick.
        session->battleView->await_hover = session->battleView->skipHover = true;
        return;
    }
    else if ((x < session->map.viewWidth()) && (y < viewport::height) && battleTile(session, x, y, &column, &row))
    {
        if (hintTile(game, session, unit, column, row, text))
        {
            return;
        }
    }
    else
    {
        int id = commandAt(game);

        adjustHint(session, id);

        if (!session->map.fullWidth && (x >= viewport::mapLeft) && (x < viewport::mapRight) && (y >= viewport::mapTop) &&
            (y < viewport::mapBottom))
        {
            id = battle_input_layout::mapCommand;
        }

        std::array<char, game_limits::messageBytes> buffer{};

        if (!message(text, id, buffer.data(), sizeof buffer))
        {
            return;
        }

        char * placeholder = strstr(buffer.data(), "%s");

        if (placeholder == nullptr)
        {
            strcpy(game->notice.data(), buffer.data());
        }
        else if ((id >= battle_input_id::north) && (id < battle_input_id::north + board::directions))
        {
            *placeholder = 0;
            text::write(game->notice,
                        "%.40s%s%.40s",
                        buffer.data(),
                        unit->unitType->name.data(),
                        &buffer.at(static_cast<size_t>(placeholder - buffer.data()) + 2));
        }
        else if (id == battle_input_id::fire)
        {
            message(text, battle_input_layout::fireButtonHint, game->notice.data(), sizeof game->notice);
        }
    }
}

} // namespace

bool prepareBattle(Game * game)
{
    Session * session = &game->session;

    if ((session->count == 0) || session->battle)
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((mapTile(session->map, unit->position.x, unit->position.y) == nullptr) ||
            (!session->restored && isHuman(*session, unit->armyIndex) &&
             ((unit->flags & (unit_flag::done | unit_flag::destroyed)) == 0U)))
        {
            return false;
        }
    }

    session->battle.reset(new (std::nothrow) Battle{});
    Battle * battle = session->battle.get();

    if (battle == nullptr)
    {
        return false;
    }

    for (int i = 0; i < session->count; i++)
    {
        if (session->units.at(i).unitType->key == unit_key::dragster)
        {
            battle->deflectorShields = true;
        }
    }

    session->search.routeCosts.allocate(static_cast<size_t>(session->map.width) * session->map.height);
    session->search.influence = createSight(session->map.width, session->map.height);

    if (!session->search.routeCosts || !session->search.influence || !phaseMessages(game, *session->battleView) ||
        !controls(game) || !loadWalk(game))
    {
        endBattle(game);
        return false;
    }

    return true;
}

void flashTarget(Session * session, const Unit * unit)
{
    BattleView & view = *session->battleView;
    const Unit * foe = &session->units.at(unit->target);
    const Position target = foe->position;
    Pixel offset;

    if ((foe->flags & unit_flag::squad) != 0U)
    {
        offset = memberOffset(*foe, 4);
    }

    view.target_x = (target.x * board::tilePixels) + offset.x;
    view.target_y = groundY(session->map, target) + offset.y;
    view.target_frame = view.target_delay = 0;
    view.target_cycles = 3;
}

bool startBattle(Game * game)
{
    if (!prepareBattle(game))
    {
        return false;
    }

    enterBattle(game);
    return true;
}

namespace
{

void prepareBattlePoses(Game * game, Session * session)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);
        UnitView & unitView = session->viewOf(*unit);
        unit->position.facing = board::standing(board::facing(unit->position.facing));

        if (!session->restored)
        {
            unit->route.goal = unit->position;

            /* Stamp the deployment footprint again to mark overlapping secondary tiles for repair. */
            if (((unit->unitType->flags & unit_type_flag::wide) != 0U) &&
                (unit->unitType->footprintByFacing.at(board::facing(unit->position.facing)) != 0U))
            {
                unit->flags |= unit_flag::footprintPending;
            }
        }

        std::array<std::array<int8_t, 2>, board::squadMembers> deployed{};
        memcpy(deployed.data(), unit->memberOffsets.data(), sizeof deployed);
        positionSquadMembers(*game, *unit);

        /* Keep the next SET frame if the action and anchor are unchanged. The stopped clock has
           not painted a frame yet. */
        for (int j = 0; j < board::squadMembers; j++)
        {
            unitView.nextPose.at(j) = session->painted && ((unit->flags & unit_flag::squad) != 0U) &&
                                      (memcmp(deployed.at(j).data(), unit->memberOffsets.at(j).data(), 2) == 0);
        }
    }

    /* Finish all squad jitter before rolling movement points. Both draw from the same
       random stream. */
    if (!session->restored)
    {
        for (int i = 0; i < session->count; i++)
        {
            refreshAllowance(session->units.at(i), session->turn, Dice{game->random});
        }
    }

    session->painted = false;
}

void prepareBattleUnits(Game * game, Session * session, Battle * b)
{
    prepareBattlePoses(game, session);
    session->last_pending = 0;
    /* Cycle only on a null restore. Keep a saved selection even when it belongs to the
       outgoing opponent. */
    const bool select = !session->restored || b->noSelection;
    const bool cycle =
        session->restored ? b->noSelection : (session->units.at(session->selected).flags & unit_flag::destroyed) != 0U;

    if (cycle && (session->currentPlayer == session->viewer))
    {
        const int index = eligibleUnit(*session, -1, game->playMode != 0);

        if (index >= 0)
        {
            session->selected = index;
            b->bank = weapon_bank::selection(session->units.at(index).shotsRemaining);
            b->noSelection = false;
        }
    }

    if (select && !b->noSelection && (session->currentPlayer == session->viewer))
    {
        aimSelected(*game);
        selectionSound(game, &session->units.at(session->selected), true);
    }

    if (!session->restored)
    {
        session->show_hint = session->campaignRegimentCount != 0;
    }

    const Position first = session->units.at(session->selected).position;

    /* A computer opening starts without a selection. The corner map stays at its origin until a
       unit outside that viewport needs tracking. */
    if (b->noSelection || ((session->currentPlayer != session->viewer) && !session->restored))
    {
        b->noSelection = true;
        session->left = session->top = 0;
    }
    else
    {
        centreView(session, first.x, first.y);
    }
}

} // namespace

void enterBattle(Game * game)
{
    game->specialUnits = false;
    Session * session = &game->session;
    session->view.edgeTicks = 0;
    session->view.cursorOnMap = false;
    Battle * b = session->battle.get();
    BattleView & view = *session->battleView;
    session->deploy_timer.cancel();
    session->corner_map_timer.cancel();
    session->flags &= ~(session_flag::deployment | session_flag::tacticalSave);
    session->moveInFormation = false;

    if (!session->restored)
    {
        session->turn = 1;
        session->selected = 0;
        session->zoom = board::fullZoom;
    }

    b->speed = 2;
    /* Each placement adds to the delay after deployment resets it. The first animation
       callback can release an immediate handover before the activity timer shows the next-player
       dialog. */
    b->activity.wait(session->placementProgress);
    session->placementProgress = 0;

    if (b->deflectorShields)
    {
        rebuildDeflectorShields(*session);
    }

    b->lastUnitIndex = -1;

    if ((session->flags & (session_flag::quickBattle | session_flag::defence)) == 0)
    {
        session->armies.front().armyType = session->armyType;
        session->armies.at(1).armyType = session->armyType + 1;

        if (session->campaignRegimentCount == 0)
        {
            session->armies.front().companies = 1;
        }

        session->armies.at(1).companies = battleRegion(*session)->enemy.companies;
    }

    b->bank = session->saved_bank;
    view.repaint = true;
    session->battleView->speed_button = 1;

    if (session->restored && (game->picker.owners || hoveringOverKustomForceField(game)))
    {
        view.key_hover = battle_input_id::zoomIn;
    }

    // In Quick Battle, buildings and trees still react to the allies seen during deployment.
    if (!session->restored && ((session->flags & session_flag::quickBattle) == 0))
    {
        clearLinesOfSight(*session, binary::bit(session->armyCount) - 1);
    }

    session->battleView->terrain_dirty |= checkBuildings(*session);

    // Passengers and expended launchers share the embarked bit and keep their saved sightings.
    for (int i = session->count - 1; i >= 0; i--)
    {
        Unit & unit = session->units.at(i);

        if ((unit.flags & unit_flag::embarked) == 0U)
        {
            updateLinesOfSight(*session, unit);
        }
    }

    for (int i = 0; i < session->map.width * session->map.height; i++)
    {
        session->map.tiles.at(i).outside = false;
    }

    const Region * region = battleRegion(*session);

    for (unsigned i = 0; i < region->objectiveCount; i++)
    {
        if (!session->restored && ((session->flags & session_flag::quickBattle) == 0))
        {
            session->objectiveOwner.at(i) = -1;
        }

        const int x = static_cast<int32_t>(region->objectives.at(i).front());
        const int y = static_cast<int32_t>(region->objectives.at(i).at(1));

        if (Tile * tile = mapTile(session->map, x, y))
        {
            tile->objective = true;
        }
    }

    prepareBattleUnits(game, session, b);

    boundView(session);
    game->timers.schedule(session->corner_map_timer, &session->map, battle_input_layout::mapMs, game->now);
    game->timers.schedule(b->activityTimer, b, battle_input_layout::activityIntervalMs, game->now);
    game->timers.schedule(b->animation, b, battle_input_layout::animationMs, game->now);
    /* The playlist keeps a one-second timer even at zero volume. */
    startTrack(game, game->playlist.at(game->track_index));
    game->timers.schedule(b->music, game->playlist.data(), battle_input_layout::listMs, game->now);
    game->screen = Screen::Battle;
    game->pressed = 0;

    if (session->currentPlayer == session->viewer)
    {
        hint(game);
    }
    else
    {
        session->cursor = 0;
        b->localFacing = -1;
        view.hide_hint = true;
    }
}

namespace
{

bool reviewing(const Session * session)
{
    return (session->currentPlayer == session->viewer) && (session->review != 0) && !isHotseat(*session) &&
           (session->battle->activity.is(BattleActivity::Handover) ||
            session->battle->activity.is(BattleActivity::MovingRoutedUnits));
}

void drawUnitStatus(Game * game, bool dismissed);

void drawMoraleScores(const Game * game,
                      Session * session,
                      Surface * out,
                      std::array<char, battle_input_layout::captionBytes> & text)
{
    for (int i = 0; i < session->armyCount; i++)
    {
        int score = session->armies.at(i).moraleScore;
        /* The victory prompt covers the last painted scores. An army whose last flyer just
           parked can already have a morale score of zero. */
        const bool parked = !session->battle->noSelection && (session->units.at(session->selected).recallFrame != 0) &&
                            (session->units.at(session->selected).armyIndex == i);

        if (((isHotseat(*session) || (session->viewer != 0) || parked) && (game->screen == Screen::Vanquished)) ||
            (((session->viewer != 0) || parked) && reviewing(session)) ||
            ((game->screen == Screen::Battle) &&
             ((isHotseat(*session) ? session->currentPlayer : static_cast<int>(session->currentPlayer != session->viewer)) !=
              0) &&
             (session->battle->activity.is(BattleActivity::Handover) ||
              session->battle->activity.is(BattleActivity::MovingRoutedUnits))))
        {
            score = session->battleView->displayedMoraleScore.at(i);
        }

        text::write(text, "%d", score);
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::scoreX + (i % 2 * battle_input_layout::scorePitch) -
                      textWidth(session->view.small_font.asFile(), text.data()),
                  battle_input_layout::scoreY + (i / 2 * battle_input_layout::scoreRow),
                  palette::armies.at(i));
    }
}

// The victory prompt opens before the panel changes to the next army.
bool keepsRemotePanel(const Session & session)
{
    return session.battle->outgoing != session.viewer;
}

bool drawPhaseStatus(Game * game,
                     Session * session,
                     Surface * out,
                     std::array<char, battle_input_layout::captionBytes> & text,
                     bool dismissed)
{
    const Reader table = resource(session->view.messages.asFile(), "MouseMess");

    if (message(table, battle_input_layout::ownerMessage, text.data(), sizeof text))
    {
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::titleY,
                  palette::light);
    }

    const bool current = (session->currentPlayer != session->viewer) && (game->screen != Screen::Vanquished);
    const int armyIndex =
        current ? session->currentPlayer : session->battle->outgoing.value_or(previousArmy(*session, session->currentPlayer));
    paintText(out,
              game->font.asFile(),
              session->armies.at(armyIndex).armyLeader.data(),
              battle_input_layout::textX,
              battle_input_layout::nameY,
              palette::armies.at(armyIndex));

    if (message(table, battle_input_layout::scoreMessage, text.data(), sizeof text))
    {
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::scoreTitleY,
                  palette::light);
    }

    for (int i = 0; i < session->armyCount; i++)
    {
        text::write(text, "%d", session->armies.at(i).moraleScore);
        /* Measure all four positions, including padding spaces, but stop painting at the
           terminator. */
        const int padding = 4 - static_cast<int>(strlen(text.data()));
        int width = textWidth(game->font.asFile(), text.data());

        if (padding > 0)
        {
            width += padding * textWidth(game->font.asFile(), " ");
        }

        paintText(out,
                  game->font.asFile(),
                  text.data(),
                  battle_input_layout::columnX + (battle_input_layout::columnPitch * (i % 2)) - width,
                  battle_input_layout::valueY + (i / 2 * battle_input_layout::remoteScoreRow),
                  palette::armies.at(i));
    }

    text::write(text, "Turn %d", session->turn);
    paintText(out, game->font.asFile(), text.data(), battle_input_layout::textX, battle_input_layout::totalY, palette::light);

    /* Closing the modal restores only its saved rectangle. A remote
       label may extend beyond the right edge of the announcement. */
    if (dismissed)
    {
        int right = game->prompt.x + game->prompt.w;

        if (right <= viewport::mapLeft)
        {
            return true;
        }

        right = std::min(right, battle_input_layout::panelRight);

        std::array<std::array<uint16_t, battle_input_layout::panelWidth>, battle_input_layout::panelHeight> edge{};
        const size_t bytes = (628 - right) * sizeof(uint16_t);

        for (int j = 0; j < battle_input_layout::panelHeight; j++)
        {
            memcpy(edge.at(j).data(), &out->pixels.at(battle_input_layout::panelY + j).at(right), bytes);
        }

        fill(out,
             Rect{
                 .x = viewport::mapLeft,
                 .y = battle_input_layout::panelY,
                 .w = battle_input_layout::panelWidth,
                 .h = battle_input_layout::panelHeight,
             },
             palette::paper);

        if (!session->battle->noSelection)
        {
            drawUnitStatus(game, true);
        }

        for (int j = 0; j < battle_input_layout::panelHeight; j++)
        {
            memcpy(&out->pixels.at(battle_input_layout::panelY + j).at(right), edge.at(j).data(), bytes);
        }
    }

    return false;
}

void drawStatus(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    std::array<char, battle_input_layout::captionBytes> text{};
    fill(out,
         Rect{
             .x = battle_input_layout::scoreLeft,
             .y = battle_input_layout::scoreTop,
             .w = battle_input_layout::scoreWidth,
             .h = battle_input_layout::scoreHeight,
         },
         palette::paper);

    drawMoraleScores(game, session, out, text);

    fill(out,
         Rect{
             .x = viewport::mapLeft,
             .y = battle_input_layout::panelY,
             .w = battle_input_layout::panelWidth,
             .h = battle_input_layout::panelHeight,
         },
         palette::paper);
    const bool dismissed = (game->screen == Screen::Battle) && reviewing(session);

    if (session->battle->noSelection && (session->review != 0) && (game->screen != Screen::Vanquished) && !dismissed)
    {
        return;
    }

    if (session->battle->activity.is(BattleActivity::MovingRoutedUnits) ||
        session->battle->activity.is(BattleActivity::MovingBarrages))
    {
        const int id = session->battle->activity.is(BattleActivity::MovingBarrages) ? 0x275a : 0x275b;

        if (!message(resource(session->view.messages.asFile(), "MouseMess"), id, text.data(), sizeof text))
        {
            return;
        }

        char * last = strrchr(text.data(), ' ');

        if ((last != nullptr) && (textWidth(game->font.asFile(), text.data()) > battle_input_layout::panelWidth))
        {
            *last = 0;
            paintText(out,
                      game->font.asFile(),
                      &text.at(static_cast<size_t>(last - text.data()) + 1),
                      battle_input_layout::textX,
                      battle_input_layout::secondLine,
                      palette::light);
        }

        paintText(
            out, game->font.asFile(), text.data(), battle_input_layout::textX, battle_input_layout::detailY, palette::light);
        return;
    }

    /* The announcement covers the remote panel before the new local selection takes effect. */
    const bool remote = game->screen == Screen::Vanquished
                            ? keepsRemotePanel(*session)
                            : (session->currentPlayer != session->viewer) &&
                                  ((game->screen != Screen::Battle) || !session->battle->activity.is(BattleActivity::Handover));

    if (dismissed || remote)
    {
        if (drawPhaseStatus(game, session, out, text, dismissed))
        {
            return;
        }

        return;
    }

    drawUnitStatus(game, false);
}

void formatAllowance(std::span<char> text, const UnitType & type, int movementPoints, int shotsRemaining)
{
    const int primary = weapon_bank::value(shotsRemaining, weapon_bank::primary);
    const int secondary = weapon_bank::value(shotsRemaining, weapon_bank::secondary);
    const int oneShot = weapon_bank::value(shotsRemaining, weapon_bank::oneShot);
    const int tertiary = weapon_bank::value(shotsRemaining, weapon_bank::tertiary);

    if (type.lastBankStarts.back() != 0)
    {
        if (type.lastBankStarts.front() != 0)
        {
            text::write(text, "%d move, %d/%d/%d/%d fire", movementPoints, primary, secondary, oneShot, tertiary);
        }
        else
        {
            text::write(text, "%d move, %d/%d/%d fire", movementPoints, primary, secondary, tertiary);
        }
    }
    else if (type.lastBankStarts.front() != 0)
    {
        // A launcher with an empty primary weapon slot displays only the One Shot bank.
        if (type.weapons.front() == -2)
        {
            text::write(text, "%d move, %d fire", movementPoints, oneShot);
        }
        else
        {
            text::write(text, "%d move, %d/%d/%d fire", movementPoints, primary, secondary, oneShot);
        }
    }
    else if (type.split != 0)
    {
        text::write(text, "%d move, %d/%d fire", movementPoints, primary, secondary);
    }
    else
    {
        text::write(text, "%d move, %d fire", movementPoints, primary);
    }
}

void drawMovementStatus(Session * session,
                        Surface * out,
                        const Unit * unit,
                        const UnitType * unitType,
                        int movementPoints,
                        int shotsRemaining,
                        std::array<char, battle_input_layout::captionBytes> & text)
{
    if (session->campaignRegimentCount != 0)
    {
        const int rank = detachmentExperience(*session, unit->armyIndex, unit->detachment);
        const int base = session->armies.at(unit->armyIndex).armyType == army_type::imperial ? 0 : 2;

        if (rank != 1)
        {
            blit(out,
                 &session->battleView->badges,
                 base + static_cast<int>(rank == 2),
                 viewport::mapLeft,
                 battle_input_layout::panelY,
                 true);
        }
    }

    const int detachmentSlot = session->armies.at(unit->armyIndex).detachmentSlots.at(unit->detachment);
    text::write(text,
                "%c%d %s",
                'A' + session->armies.at(unit->armyIndex).company.at(unit->detachment),
                detachmentSlot,
                unitType->name.data());
    paintText(out,
              session->view.small_font.asFile(),
              text.data(),
              battle_input_layout::nameX,
              battle_input_layout::titleY,
              palette::white);
    formatAllowance(text, *unitType, movementPoints, shotsRemaining);
    paintText(out,
              session->view.small_font.asFile(),
              text.data(),
              battle_input_layout::nameX,
              battle_input_layout::nameY,
              palette::white);
    const std::array<int, 4> weaponSlotIndices = {
        {0, unitType->split, unitType->lastBankStarts.front(), unitType->lastBankStarts.back()},
    };
    int bank = weapon_bank::primary;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        for (int j = 1; j < 4; j++)
        {
            if ((i != 0) && (weaponSlotIndices.at(j) == i))
            {
                bank = j;
            }
        }

        const Weapon * weapon = unitWeapon(*unit, i);

        if (weapon == nullptr)
        {
            continue;
        }

        const bool selected = (bank == session->battle->bank) && ((bank != weapon_bank::oneShot) || selectedRound(*unit, i));
        int ink = selected ? palette::light : palette::white;

        if (weapon_bank::value(shotsRemaining, bank) == 0)
        {
            ink = palette::disabled(ink);
        }

        const int quantity = ((unit->flags & unit_flag::titan) != 0U) ? unit->quantity.at(i) : unitType->weaponsInSlot.at(i);
        text::write(text, "%d %s", quantity, weapon->name.data());
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::detailY + (i * battle_input_layout::linePitch),
                  ink);
    }
}

void drawDefenceStatus(bool dismissed,
                       Session * session,
                       Surface * out,
                       const Unit * unit,
                       const UnitType * unitType,
                       std::array<char, battle_input_layout::captionBytes> & text)
{
    if ((unit->flags & unit_flag::multipleHits) != 0U)
    {
        text::write(text, "%d/%d hits/Move ", unitType->hits - unit->hitsTaken, unitType->hits);
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::statusY,
                  palette::light);
        int x = battle_input_layout::textX + textWidth(session->view.small_font.asFile(), text.data());

        for (int i = 0; i < 2; i++)
        {
            const bool disabled = (unit->disabledWeaponSlotsAndDrive & (0x8000U >> static_cast<unsigned>(i))) != 0U;
            const char * status = disabled ? "XX" : "OK";
            paintText(out,
                      session->view.small_font.asFile(),
                      status,
                      x,
                      battle_input_layout::statusY,
                      disabled ? palette::light : palette::white);

            if (i == 0)
            {
                x += textWidth(session->view.small_font.asFile(), status);
                paintText(out, session->view.small_font.asFile(), "/Sys ", x, battle_input_layout::statusY, palette::light);
                x += textWidth(session->view.small_font.asFile(), "/Sys ");
            }
        }
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        int count = 0;

        for (int i = 0; i < board::squadMembers; i++)
        {
            count += static_cast<int>(unit->isAlive(i));
        }

        text::write(text, "%d/%d team members", count, squadSize(*unit->unitType));
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::statusY,
                  palette::light);
    }
    else if ((unit->flags & unit_flag::flyer) != 0U)
    {
        const int height = (unit->flightDelta != 0) ? unit->flightStart : unit->altitude;
        text::write(text, "Height %d", height / board::elevationStep);
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::statusY,
                  palette::light);
    }

    const int losses =
        lossPercent(dismissed ? session->battle->reviewLosses : session->armies.at(unit->armyIndex).losses.at(unit->detachment),
                    session->armies.at(unit->armyIndex).baseline.at(unit->detachment));

    if (((unit->flags & unit_flag::multipleHits) != 0U) && (unitType->shields != 0U))
    {
        const int up = unit->shields - unit->shieldsDown;

        if (losses != 0)
        {
            text::write(text, "%d/%d Shlds/%d%% Suppress", up, unit->shields, losses);
        }
        else
        {
            text::write(text, "%d/%d Shields", up, unit->shields);
        }

        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::orderY,
                  palette::light);
    }
    else if (losses != 0)
    {
        text::write(text, "%d%% Suppression", losses);
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::orderY,
                  palette::light);
    }
}

void drawUnitStatus(Game * game, bool dismissed)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    const Unit * unit = &session->units.at(session->selected);
    const UnitType * unitType = unit->unitType;
    const int movementPoints = dismissed ? session->battle->reviewMovementPoints : unit->movementPoints;
    const int shotsRemaining = dismissed ? session->battle->reviewShotsRemaining : unit->shotsRemaining;
    std::array<char, battle_input_layout::captionBytes> text{};
    Image icon = game->unit_icons.asImage();
    icon.frames = icon.height / battle_input_layout::iconSide;
    icon.height = battle_input_layout::iconSide;
    blit(out, &icon, art::iconIndex(unitType->icon), viewport::mapLeft, battle_input_layout::panelY, false);

    /* Green and veteran badges share the portrait's origin. The opening preset explicitly
       promotes all its recruits to regular. */
    drawMovementStatus(session, out, unit, unitType, movementPoints, shotsRemaining, text);

    drawDefenceStatus(dismissed, session, out, unit, unitType, text);

    /* Count passengers only on panel refresh. Disembarking disables undo but leaves the
       displayed count stale until reselection. */
    BattleView & view = *session->battleView;

    if (view.passengerPanelUnit != session->selected + 1)
    {
        view.passengerPanelUnit = session->selected + 1;
        view.displayedPassengerCount = 0;

        if ((unit->armyIndex == session->viewer) && ((unitType->flags & unit_type_flag::transport) != 0U))
        {
            for (int i = 0; i < session->count; i++)
            {
                view.displayedPassengerCount += static_cast<int>(session->units.at(i).transportId == unit->id);
            }
        }
    }

    if (view.displayedPassengerCount != 0)
    {
        text::write(text, "Transporting %d Unit(s).", view.displayedPassengerCount);
        paintText(out,
                  session->view.small_font.asFile(),
                  text.data(),
                  battle_input_layout::textX,
                  battle_input_layout::footerY,
                  palette::light);
    }
}

} // namespace

namespace
{

void restoreExposedArea(Game * game, const Session * session, Battle * battle)
{
    BattleView & view = *session->battleView;

    const Rect rect = view.exposed;

    const int viewWidth = session->map.viewWidth();

    if (!view.repaint && (rect.w != 0) && (rect.x < viewWidth))
    {
        const int width = std::min(viewWidth - rect.x, rect.w);

        for (int y = rect.y; (y < rect.y + rect.h) && (y < viewport::height); y++)
        {
            memcpy(std::span{view.map_pixels.at(y)}.subspan(rect.x).data(),
                   std::span{game->surface.pixels.at(y)}.subspan(rect.x).data(),
                   width * sizeof(uint16_t));
        }
    }

    view.exposed = Rect{};

    /* Commands update controls immediately. Sprite changes are presented
       on the next animation tick, even if several commands intervene. */
    for (int y = 0; y < viewport::height; y++)
    {
        if (view.repaint)
        {
            std::copy_n(game->surface.pixels.at(y).data(), viewWidth, view.map_pixels.at(y).data());
        }
        else
        {
            std::copy_n(view.map_pixels.at(y).data(), viewWidth, game->surface.pixels.at(y).data());
        }
    }

    if (view.repaint && !view.zoom_changed && view.refresh_hint && (game->screen == Screen::Battle))
    {
        if ((session->cursor != battle_input_layout::targetCursor) && (session->cursor != battle_input_layout::shadowCursor))
        {
            hint(game);
        }

        battle->routePreview = false;
        view.refresh_hint = false;
    }
}

void selectFacingDialFrame(const Session * session,
                           const Battle * battle,
                           const Unit * unit,
                           bool detached,
                           bool remote,
                           bool restore,
                           int id,
                           int & frame)
{
    const BattleView & view = *session->battleView;

    int facing = battle->activity.is(BattleActivity::Moving) || battle->activity.is(BattleActivity::RotatingToFire)
                     ? view.panelFacing
                     : board::facing(unit->position.facing);

    if (unit->route.rotating && (unit->route.count != 0) && !unit->route.active)
    {
        if (battle->activity.idle())
        {
            facing = unit->undo.valid ? view.panelFacing : unit->route.facing;
        }
        else if (battle->activity.is(BattleActivity::Handover))
        {
            facing = battle->localFacing;
        }
    }

    if (remote || (detached && !restore))
    {
        facing = battle->localFacing;
    }
    else if (battle->noSelection && (session->review != 0))
    {
        facing = 0;
    }

    if (((facing >= 0) && (id == battle_input_id::north + facing)) ||
        ((id == battle_input_id::detachment) && session->moveInFormation))
    {
        frame += 3;
    }
}

void drawPanelButton(Game * game,
                     const Battle * battle,
                     const Unit * unit,
                     bool remote,
                     bool restore,
                     const Button * button,
                     int id,
                     int & frame)
{
    if (id == battle_input_id::rangeButton)
    {
        frame += 3 * battle->rangeOverlay;
    }

    if (id == battle_input_id::undo)
    {
        bool enabled = unit->undo.valid;

        /* With no visible opponent, keep the outgoing local button
           state, including any movement still eligible for undo. */
        if (remote && battle->noSelection)
        {
            enabled = battle->localUndo;
        }

        if (remote && (battle->localFacing < 0))
        {
            enabled = true;
        }

        if ((battle->activity.is(BattleActivity::Handover) || battle->activity.is(BattleActivity::MovingRoutedUnits)) &&
            (game->screen == Screen::Battle))
        {
            enabled = battle->localUndo;
        }

        if (!enabled || (battle->activity.is(BattleActivity::Moving) && unit->route.rotating &&
                         (unit->movementPoints == unit->undo.movementPoints)))
        {
            frame = 3;
        }
    }

    if (restore)
    {
        if ((id < battle_input_id::north) || (id >= battle_input_id::north + board::directions))
        {
            return;
        }

        Image part = button->art.asImage();
        const int rows = game->prompt.y + game->prompt.h - button->rect.y;

        if ((rows <= 0) || (frame >= part.frames))
        {
            return;
        }

        const auto framePixels = static_cast<size_t>(part.width) * part.height;
        part.pixels = part.view().subspan(framePixels * frame, framePixels).data();
        part.frames = 1;

        part.height = std::min(rows, part.height);

        blit(&game->surface, &part, 0, button->rect.x, button->rect.y, true);
    }
    else
    {
        blit(&game->surface, &button->art, frame, button->rect.x, button->rect.y, true);
    }
}

void drawBattleHint(Game * game, const Session * session, const Battle * battle)
{
    if ((session->painted || session->show_hint) && !session->battleView->hide_hint &&
        ((game->screen != Screen::Vanquished) || battle->skippedOpponents))
    {
        drawHint(game);
    }
}

} // namespace

namespace
{

void drawPanelControls(Game * game,
                       const Session * session,
                       const Battle * battle,
                       const Unit * unit,
                       bool ork,
                       int hover,
                       bool detached)
{
    BattleView & view = *session->battleView;

    for (int i = 0; i < battle_input_id::buttons * (detached ? 2 : 1); i++)
    {
        /* The remote panel keeps the facing dial in dialog traversal order. The local panel repaints
           in ascending control ID order. */
        const bool remote = ((session->currentPlayer != session->viewer) && (session->review == 0) &&
                             (!battle->activity.is(BattleActivity::Handover) || (game->screen != Screen::Battle))) ||
                            ((game->screen == Screen::Vanquished) && keepsRemotePanel(*session));
        const bool restore = i >= battle_input_id::buttons;
        const bool reverse = detached || (remote && !battle->activity.is(BattleActivity::MovingRoutedUnits) &&
                                          !battle->activity.is(BattleActivity::MovingBarrages));
        const int initial = reverse ? battle_input_id::buttons - 1 - i : i;
        const int index = restore ? i - battle_input_id::buttons : initial;
        const Button * button = &(ork ? view.ork_buttons : view.buttons).at(index);

        if (session->map.fullWidth && (button->rect.y < viewport::height))
        {
            continue;
        }

        const int id = button->command;
        int frame = game->pressed == id ? 2 : static_cast<int>(hover == id);
        selectFacingDialFrame(session, battle, unit, detached, remote, restore, id, frame);

        if ((id == battle_input_id::panel) && session->map.fullWidth && (frame != 2))
        {
            frame += 3;
        }

        drawPanelButton(game, battle, unit, remote, restore, button, id, frame);
    }
}

} // namespace

void drawBattle(Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
    const Unit * unit = &session->units.at(session->selected);
    const bool ork = session->armies.at(session->viewer).armyType == army_type::ork;
    blit(&game->surface, ork ? &view.ork_background : &view.background, 0, 0, 0, false);
    drawBattleTerrain(game);
    drawSprites(game);
    /* Exposing a modal rectangle flushes the current sprite runs inside
       the rectangle even if the next animation tick is not yet due. */
    restoreExposedArea(game, session, battle);

    view.repaint = false;
    int hover = game->screen == Screen::Battle ? commandAt(game) : 0;

    if ((game->screen == Screen::Battle) && (view.key_hover != 0))
    {
        hover = view.key_hover;
    }

    const bool detached = reviewing(session);

    /* The dialog restores the covered part of the facing dial in local
       radio order. The uncovered rows still have the remote paint order. */
    view.displayedHover = hover;
    drawPanelControls(game, session, battle, unit, ork, hover, detached);

    if (session->map.fullWidth)
    {
        drawBattleHint(game, session, battle);
        return;
    }

    for (int i = 0; i < battle_order::SetSpeed::fastest; i++)
    {
        fill(&game->surface,
             view.speeds.at(i),
             view.speed_button == i + 1 ? battle_input_layout::activeSpeed : battle_input_layout::inactiveSpeed);
    }

    drawStatus(game);

    drawBattleHint(game, session, battle);
}

namespace
{

// Shows BattleView::order_error.
bool openError(Game * game)
{
    if (!layoutPrompt(game, game->session.battleView->order_error.data()))
    {
        return false;
    }

    game->answers.front().rect.x = game->prompt.x + ((game->prompt.w - game->answers.front().rect.w) / 2);
    game->focus = game->pressed = 0;
    game->screen = Screen::Disabled;
    return true;
}

// The number replaces the placeholder that some messages have.
void orderError(Game * game, int messageId, int number = 0)
{
    const Session * session = &game->session;
    BattleView & view = *session->battleView;

    if (messageId != 0)
    {
        if (!message(resource(session->view.messages.asFile(), "MouseMess"),
                     messageId,
                     view.order_error.data(),
                     sizeof view.order_error))
        {
            return;
        }

        std::string text{view.order_error.data()};

        if (const size_t at = text.find("%d"); at != std::string::npos)
        {
            text::write(view.order_error, "%s", text.replace(at, 2, std::to_string(number)).c_str());
        }
    }
    else
    {
        strcpy(view.order_error.data(), game->disabled.data());
    }

    if (!openError(game))
    {
        return;
    }

    view.errorKeepsHint = (messageId == 0) || (messageId == battle_input_layout::entrenchError);
}

int messageFor(Rejection reason)
{
    switch (reason)
    {
        case Rejection::NoTransport:
            return battle_input_layout::noTransportError;
        case Rejection::TransportFull:
            return battle_input_layout::transportFullError;
        case Rejection::TooFar:
            return battle_input_layout::tooFarError;
        case Rejection::TooTired:
            return battle_input_layout::tooTiredError;
        case Rejection::WrongGround:
            return battle_input_layout::wrongGroundError;
        case Rejection::AirStrikeUsed:
            return battle_input_layout::airStrikeUsedError;
        case Rejection::NoFlyer:
            return battle_input_layout::noFlyerError;
        case Rejection::TransportAirborne:
            return battle_input_layout::airborneError;
        default:
            return 0;
    }
}

bool orderOrExplain(Game * game, const BattleOrder & order)
{
    const auto result = submit(*game, order);

    if (!result)
    {
        orderError(game, messageFor(result.error()));
    }

    return result.has_value();
}

// Returns false if there is no unit to select again.
bool returnFromAirStrike(Game * game)
{
    const Session & session = game->session;
    return submit(*game, battle_order::RecallAirStrike{}) && !session.units.at(session.selected).detached;
}

void callAirStrike(Game * game)
{
    Session & session = game->session;
    BattleView & view = *session.battleView;
    returnFromAirStrike(game);

    if (!orderOrExplain(game, battle_order::CallAirStrike{}))
    {
        return;
    }

    view.embarking = false;
    view.repaint = true;
    view.picked = false;
    followUnit(game, &session.units.at(session.selected), false);
}

} // namespace

void battle_view::showError(Game * game, const char * text)
{
    BattleView & view = *game->session.battleView;
    text::write(view.order_error, "%s", text);
    view.errorKeepsHint = false;
    openError(game);
}

namespace
{

void centreOnTarget(Session * session, const Unit * unit)
{
    if (unit->target >= 0)
    {
        flashTarget(session, unit);
        const Position target = session->units.at(unit->target).position;
        centreView(session, target.x, target.y);
        session->battleView->repaint = true;
    }
}

void endBattlePhase(Game * game, const Session * session)
{
    if (session->review != 0)
    {
        reviewResult(game);
    }
    else
    {
        requestEndPhase(game);
    }
}

void toggleEmbarking(Game * game, const Unit * unit)
{
    Session * session = &game->session;
    BattleView & view = *session->battleView;

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        view.embarking = !view.embarking;
        session->cursor = view.embarking ? battle_input_layout::embarkingCursor : 0;
    }
    else if ((unit->unitType->flags & unit_type_flag::transport) != 0U)
    {
        std::ignore = submit(*game, battle_order::Disembark{.unitIndex = session->selected});
        view.await_hover = true;
    }
}

bool blockedDuringReview(int id)
{
    return (id == battle_input_id::fire) || (id == battle_input_id::markUnitDone) || (id == battle_input_id::entrenchButton) ||
           (id == battle_input_id::undo) || (id == battle_input_id::transport) || (id == battle_input_id::airStrike) ||
           ((id >= battle_input_id::north) && (id < battle_input_id::north + board::directions));
}

bool changeTacticalMapView(Session & session, int id)
{
    BattleView & view = *session.battleView;

    if (id == battle_input_id::panel)
    {
        session.map.fullWidth = !session.map.fullWidth;
        boundView(&session);
        view.terrain_dirty = true;
        view.picked = false;
    }
    else if (id == battle_input_id::buildings)
    {
        session.map.markAllBuildings = !session.map.markAllBuildings;
        view.terrain_dirty |= checkBuildings(session);
    }
    else
    {
        return false;
    }

    view.repaint = true;
    return true;
}

// Returns false if the unit can't entrench.
bool finishSelected(Game * game, int id)
{
    const int unitIndex = game->session.selected;

    if (id == battle_input_id::next)
    {
        return true;
    }

    if (id == battle_input_id::markUnitDone)
    {
        std::ignore = submit(*game, battle_order::MarkUnitDone{.unitIndex = unitIndex});
        return true;
    }

    const auto result = submit(*game, battle_order::Entrench{.unitIndex = unitIndex});

    if (!result && (result.error() == Rejection::WrongGround))
    {
        orderError(game, battle_input_layout::wrongGroundError);
    }
    else if (!result && (result.error() == Rejection::TooTired))
    {
        orderError(game, battle_input_layout::entrenchError, game->session.units.at(unitIndex).unitType->halfMovementRate);
    }

    return result.has_value();
}

void issueBattleOrder(Game * game, int id, Session * session, const Battle * battle, const Unit * unit)
{
    if (id == battle_input_id::codexButton)
    {
        codex::openFromMap(*game, battle->noSelection ? nullptr : unit->unitType);
        return;
    }

    if (changeTacticalMapView(*session, id))
    {
        showRange(*game);
        return;
    }

    if (id == battle_input_id::airStrike)
    {
        callAirStrike(game);
    }
    else if (id == battle_input_id::optionsButton)
    {
        openOptions(game);
    }
    else if (id == battle_input_id::fire)
    {
        std::ignore = submit(*game, battle_order::Fire{.unitIndex = session->selected, .bank = battle->bank});
    }
    else if (id == battle_input_id::aim)
    {
        std::ignore = submit(*game, battle_order::CycleTarget{.unitIndex = session->selected, .bank = battle->bank});
        centreOnTarget(session, unit);
    }
    else if (id == battle_input_id::finish)
    {
        returnFromAirStrike(game);
        endBattlePhase(game, session);

        if (!session->battle)
        {
            return;
        }
    }
    else if (id == battle_input_id::detachment)
    {
        std::ignore = submit(*game, battle_order::SetFormation{.together = !session->moveInFormation});
    }
    else if ((id == battle_input_id::transport) && !battle->noSelection)
    {
        toggleEmbarking(game, unit);
    }
    else if (id == battle_input_id::rangeButton)
    {
        const int mode = (battle->rangeOverlay + 1) % battle_order::ShowRange::modes;
        std::ignore = submit(*game, battle_order::ShowRange{.mode = mode});
        return;
    }
    else if ((id == battle_input_id::entrenchButton) && unit->entrenched)
    {
        std::ignore = submit(*game, battle_order::Unentrench{.unitIndex = session->selected});
    }
    else if ((id == battle_input_id::next) || (id == battle_input_id::entrenchButton) || (id == battle_input_id::markUnitDone))
    {
        if (!finishSelected(game, id))
        {
            return;
        }

        std::ignore = submit(*game, battle_order::CycleUnit{});
    }
    else if (id == battle_input_id::undo)
    {
        orderOrExplain(game, battle_order::Undo{.unitIndex = session->selected});
    }
    else if ((id >= battle_input_id::north) && (id < battle_input_id::north + board::directions))
    {
        std::ignore = submit(*game, battle_order::Face{.unitIndex = session->selected, .facing = id - battle_input_id::north});
    }
    else if (id != 0)
    {
        strcpy(game->notice.data(), "This command is not ported yet.");
    }

    showRange(*game);
}

void command(Game * game, int id)
{
    if ((id != battle_input_id::optionsButton) && (id != battle_input_id::fire))
    {
        clickSound(game);
    }

    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
    const Unit * unit = &session->units.at(session->selected);

    if ((id == battle_input_id::zoomIn) || (id == battle_input_id::zoomOut))
    {
        if (session->zoom == (id == battle_input_id::zoomIn ? board::fullZoom : 4))
        {
            return;
        }

        zoomView(session, id == battle_input_id::zoomIn);
        view.repaint = true;
        view.zoom_changed = true;
    }
    else if (id == battle_input_id::centre)
    {
        centreView(session, unit->position.x, unit->position.y);
    }
    else if ((id > battle_input_id::speedButton) && (id <= battle_input_id::speedButton + battle_order::SetSpeed::fastest))
    {
        view.speed_button = id - battle_input_id::speedButton;
        std::ignore = submit(*game, battle_order::SetSpeed{.speed = view.speed_button});
    }

    else if (battle->activity.idle() || ((session->review != 0) && (id == battle_input_id::finish)))
    {
        if ((session->review != 0) && blockedDuringReview(id))
        {
            return;
        }

        issueBattleOrder(game, id, session, battle, unit);
    }
}

} // namespace

namespace
{

bool handleBattleExit(Game * game, Input input, Session * session, const Battle * battle)
{
    if ((input.type == EventType::Quit) || ((input.type == EventType::Key) && (input.key == key_code::backspace)))
    {
        game->pressed = game->focus = 0;

        if (layoutPrompt(game, session->view.leave.data()))
        {
            game->screen = Screen::Leave;
        }

        return true;
    }

    if ((session->currentPlayer != session->viewer) ||
        (battle->activity.is(BattleActivity::Handover) && (session->review == 0)))
    {
        if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
        {
            game->x = input.x;
            game->y = input.y;
        }

        return true;
    }

    return false;
}

bool handleBattleCursor(Game * game, Input input, Session * session, const Battle * battle, int previous, int x, int y)
{
    BattleView & view = *session->battleView;

    view.shifted = (input.type != EventType::Up) && (binary::masked(input.key, cursor_button::cursorShift) != 0);

    if (!session->map.fullWidth && (x >= viewport::mapLeft) && (x < viewport::mapRight) && (y >= viewport::mapTop) &&
        (y < viewport::mapBottom))
    {
        if ((previous != 0) && (view.key_hover == 0))
        {
            view.key_hover = previous;
        }

        if (input.type == EventType::Down)
        {
            view.picked = false;
            const int row = (y - 10) / 2;
            centreView(session, ((x - viewport::mapLeft) / 2) + 1 - binary::parity(row), row);
            boundView(session);
            view.repaint = true;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return true;
    }

    if (battle->activity.idle() && hoveringOverKustomForceField(game))
    {
        if (previous != 0)
        {
            view.key_hover = previous;
        }

        if ((input.type == EventType::Down) && layoutPrompt(game, view.kustomForceFieldPrompt.data()))
        {
            game->pressed = game->focus = 0;
            game->screen = Screen::ShutdownKustomForceField;
        }

        return true;
    }

    if (battle->activity.idle() && panelHover(game))
    {
        if (previous != 0)
        {
            view.key_hover = previous;
        }

        if (input.type == EventType::Down)
        {
            panelRow(*game, x, y - battle_input_layout::panelY, true);
        }

        hint(game);
        session->show_hint = true;
        game->pressed = 0;
        return true;
    }

    return false;
}

bool handlePendingCursor(Game * game, Input input, Session * session, const Battle * battle, int x, int y)
{
    BattleView & view = *session->battleView;

    if (!battle->activity.idle() && (x < session->map.viewWidth()) && (y < viewport::height))
    {
        if (input.type != EventType::Up)
        {
            session->cursor = battle_input_layout::blockedCursor;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return true;
    }

    /* A blocked Shift order keeps its range diagnostic until the
       next hover, even after the button and modifier are released. */
    const bool blocked = (input.type == EventType::Up) && (binary::masked(input.key, cursor_button::cursorShift) != 0) &&
                         (session->cursor == 6) && battle->activity.idle() &&
                         (session->units.at(session->selected).shotsRemaining != 0);

    if (blocked)
    {
        // A real move supersedes this diagnostic. Unlike a shot, a
        // rejected order needs no second pick after the next repaint.
        view.rejectedOrderHint = true;
    }

    if (!blocked && (!view.embarking || (input.type != EventType::Down)) &&
        ((input.type != EventType::Up) ||
         (((session->units.at(session->selected).flags & unit_flag::flyer) == 0U) && !view.board_clicked)))
    {
        hint(game);
    }

    if (input.type == EventType::Up)
    {
        view.board_clicked = false;
    }

    return false;
}

void selectFriendlyUnit(Game * game, Session * session, int unitIndex)
{
    BattleView & view = *session->battleView;

    if ((unitIndex >= 0) && (session->units.at(unitIndex).armyIndex == session->viewer) &&
        orderOrExplain(game, battle_order::Embark{.unitIndex = session->selected, .transport = unitIndex}))
    {
        command(game, battle_input_id::next);
        session->battleView->board_clicked = true;
        view.hide_hint = false;
        view.await_hover = false;
        game->notice.front() = 0;
    }
}

void handlePickedUnit(Game * game, Session * session, Battle * battle, const SpritePixel * picked, int unitIndex)
{
    BattleView & view = *session->battleView;

    if ((unitIndex == session->selected) && (session->review == 0) &&
        ((session->units.at(unitIndex).flags & unit_flag::flyer) != 0U))
    {
        const int change = picked->shadow ? -battle_input_layout::heightStep : battle_input_layout::heightStep;
        std::ignore = submit(*game, battle_order::ChangeAltitude{.unitIndex = unitIndex, .change = change});
    }
    else if ((session->units.at(unitIndex).armyIndex != session->viewer) && (session->review == 0) && (session->cursor == 3))
    {
        std::ignore = submit(*game, battle_order::Charge{.unitIndex = session->selected, .target = unitIndex});
        session->cursor = session->battleView->shifted ? battle_input_layout::shiftCursor : 0;
    }
    else if ((session->units.at(unitIndex).armyIndex != session->viewer) && (session->review == 0) &&
             (session->cursor == battle_input_layout::fireCursor))
    {
        std::ignore =
            submit(*game, battle_order::Fire{.unitIndex = session->selected, .bank = battle->bank, .target = unitIndex});
        session->cursor = 0;
    }
    else if ((session->units.at(unitIndex).armyIndex == session->viewer) &&
             ((game->playMode == 0) || (session->detachmentActivated != 1) ||
              (session->units.at(unitIndex).detachment == session->units.at(session->selected).detachment)) &&
             ((session->armies.at(session->viewer).detachmentFlags.at(session->units.at(unitIndex).detachment) &
               detachment_flag::done) == 0U))
    {
        if (returnFromAirStrike(game))
        {
            return;
        }

        if (session->selected != unitIndex)
        {
            clearMarker(game);
            battle->markerTime = -1;
        }

        std::ignore = submit(*game, battle_order::Select{.unitIndex = unitIndex});
        view.marker_dx = view.marker_dy = view.marker_dz = 0;
        selectionSound(game, &session->units.at(unitIndex), true);
        battle_view::follow(game, &session->units.at(unitIndex), battle_view::Framing::IncludeTarget);
        showRange(*game);
    }
}

void targetBattleTile(Game * game, Session * session, int x, int y, int & column, int & row)
{
    if ((session->cursor == battle_input_layout::fireCursor) && battleTile(session, x, y, &column, &row))
    {
        const Position tile = {.x = column, .y = row, .facing = 0};
        std::ignore = submit(
            *game, battle_order::FireAtLocation{.unitIndex = session->selected, .bank = session->battle->bank, .tile = tile});
    }

    session->cursor = session->battleView->shifted ? battle_input_layout::shiftCursor : 0;
}

void pressBattleControl(Game * game, Session * session, const Battle * battle, int id)
{
    if (!battle->activity.idle())
    {
        session->cursor = 0;
    }

    if ((id != 0) && (id == game->pressed))
    {
        command(game, id);
    }

    game->pressed = 0;
}

} // namespace

namespace
{

void selectWeaponBank(Game & game, Input input)
{
    Session * session = &game.session;
    const Battle * battle = session->battle.get();

    if (!battle->activity.idle())
    {
        return;
    }

    const Unit * unit = &session->units.at(session->selected);
    const UnitType * unitType = unit->unitType;
    const std::array<int, 4> weaponSlotIndices = {
        {1, unitType->split, unitType->lastBankStarts.front(), unitType->lastBankStarts.at(1)},
    };
    const int bank = input.key - '1';

    if (weaponSlotIndices.at(bank) == 0)
    {
        return;
    }

    if ((bank == weapon_bank::oneShot) && (battle->bank == bank) && unitType->hasAlternateWeaponSlot())
    {
        std::ignore = submit(game, battle_order::SwitchWeaponSlot{.unitIndex = session->selected});
    }

    std::ignore = submit(game, battle_order::SelectBank{.bank = bank});

    if (battle->rangeOverlay == range_overlay::fieldOfFire)
    {
        showRange(game);
    }
}

void changeAltitude(Game * game, Input input, const Battle * battle)
{
    const Session * session = &game->session;

    if (battle->activity.idle() && (session->review == 0) && !battle->noSelection)
    {
        const bool down = (input.key == ',') || (input.key == '<');
        const int change = down ? -battle_input_layout::heightStep : battle_input_layout::heightStep;
        std::ignore = submit(*game, battle_order::ChangeAltitude{.unitIndex = session->selected, .change = change});
    }
}

void showBattlePicker(Game * game, Input input, const Battle * battle)
{
    BattleView & view = *game->session.battleView;

    if (battle->activity.idle())
    {
        if (view.key_hover == 0)
        {
            view.key_hover = commandAt(game);
        }

        openPicker(game, input.key == 's');
    }
}

void enterCheat(Game & game, int key)
{
    Session & session = game.session;
    Battle & battle = *session.battle;
    auto & cheats = battle.cheats;
    if ((key < 'a') || (key > 'z'))
    {
        cheats.letters.clear();
        return;
    }

    constexpr size_t history = 20;
    if (cheats.letters.size() == history)
    {
        cheats.letters.erase(0, 1);
    }
    cheats.letters += static_cast<char>(key);

    if (cheats.letters.ends_with("eyeofterror"))
    {
        cheats.eyeOfTerror = !cheats.eyeOfTerror;
        if (cheats.eyeOfTerror && !battle.noSelection && (session.selected >= 0) && (session.selected < session.count))
        {
            updateLinesOfSight(session, session.units.at(session.selected));
            session.battleView->repaint = true;
        }
    }
    else if (cheats.letters.ends_with("cleansingfire"))
    {
        cheats.cleansingFire = !cheats.cleansingFire;
    }
    else if (cheats.letters.ends_with("whitedwarf"))
    {
        cheats.whiteDwarf = !cheats.whiteDwarf;
    }
    else if (cheats.letters.ends_with("heretic"))
    {
        reviewResult(&game);
        return;
    }
    else
    {
        return;
    }

    cheats.letters.clear();
}

void handleBattleKey(Game * game, Input input, Session * session, const Battle * battle)
{
    BattleView & view = *session->battleView;

    switch (input.key)
    {
        case 'a':
            command(game, battle_input_id::airStrike);
            break;

        case 'h':
            command(game, battle_input_id::codexButton);
            break;

        case 'p':
            command(game, battle_input_id::buildings);
            break;

        case 'o':
        case key_code::escape:
            /* The modal dialog owns mouse motion until the map receives
               another hover. Preserve the previously highlighted button. */
            if (view.key_hover == 0)
            {
                view.key_hover = commandAt(game);
            }

            command(game, battle_input_id::optionsButton);
            break;

        case 'v':
            command(game, battle_input_id::panel);
            break;

        case 'q':
            /* The modal prompt takes the next idle poll. A queued map
               hover must not be delivered on return from the computer's phase. */
            view.await_hover = false;
            view.key_hover = battle_input_id::finish;
            view.rejectedOrderHint = false;
            command(game, battle_input_id::finish);
            break;

        case 'n':
            view.key_hover = battle_input_id::next;
            command(game, battle_input_id::next);
            break;

        case 't':
            view.key_hover = battle_input_id::aim;
            command(game, battle_input_id::aim);
            break;

        case 'b':
            view.key_hover = battle_input_id::transport;
            command(game, battle_input_id::transport);
            break;

        case key_code::keyFire:
            command(game, battle_input_id::fire);
            break;

        case ',':
        case '<':
        case '.':
        case '>':
            changeAltitude(game, input, battle);

            break;

        case 's':
        case 'l':
            showBattlePicker(game, input, battle);

            break;

        case ' ':
            command(game, battle_input_id::markUnitDone);
            break;

        case 'g':
            game->options.grid = static_cast<int>(game->options.grid == 0);
            view.projected_spans = false;
            break;

        case 'i':
            view.key_hover = battle_input_id::detachment;
            command(game, battle_input_id::detachment);
            break;

        case 'u':
            command(game, battle_input_id::undo);
            break;

        case 'c':
            command(game, battle_input_id::centre);
            break;

        case 'e':
            view.key_hover = battle_input_id::entrenchButton;
            command(game, battle_input_id::entrenchButton);
            break;

        case 'x':
            view.key_hover = battle_input_id::zoomOut;
            command(game, battle_input_id::zoomOut);
            break;

        case 'z':
            view.key_hover = battle_input_id::zoomIn;
            command(game, battle_input_id::zoomIn);
            break;

        case 'm':
        case 'f':
        {
            if (!battle->activity.idle())
            {
                break;
            }

            const int mode = input.key == 'm' ? range_overlay::fieldOfMovement : range_overlay::fieldOfFire;
            std::ignore =
                submit(*game, battle_order::ShowRange{.mode = battle->rangeOverlay == mode ? range_overlay::none : mode});
            break;
        }

        case '-':
            if (battle->speed > 1)
            {
                command(game, battle_input_id::speedButton + battle->speed - 1);
            }

            break;

        case '+':
        case '=':
            if (battle->speed < battle_order::SetSpeed::fastest)
            {
                command(game, battle_input_id::speedButton + battle->speed + 1);
            }

            break;

        case '1':
        case '2':
        case '3':
        case '4':
        {
            selectWeaponBank(*game, input);

            break;
        }

        default:
            break;
    }
}

bool orderMove(Game & game, Position goal)
{
    const Session & session = game.session;
    return submit(game,
                  battle_order::Move{
                      .unitIndex = session.selected,
                      .goal = goal,
                      .inFormation = session.moveInFormation,
                  })
        .has_value();
}

bool processBattleCursor(Game * game, Input input, Session * session, Battle * battle)
{
    BattleView & view = *session->battleView;

    const int previous = commandAt(game);
    const int x = game->x = input.x;
    const int y = game->y = input.y;

    if (handleBattleCursor(game, input, session, battle, previous, x, y))
    {
        return false;
    }

    view.key_hover = 0;
    const int id = commandAt(game);

    if (handlePendingCursor(game, input, session, battle, x, y))
    {
        return false;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = id;
        int column{};
        int row{};

        if (battle->activity.idle() && (x >= 0) && (x < session->map.viewWidth()) &&
            (static_cast<unsigned>(y) < viewport::height))
        {
            const SpritePixel * picked = pickUnit(session, x, y);
            const int unitIndex = (picked != nullptr) ? picked->owner - 1 : -1;

            if (view.embarking)
            {
                view.embarking = false;
                session->cursor = 0;

                selectFriendlyUnit(game, session, unitIndex);

                return false;
            }

            if (unitIndex >= 0)
            {
                handlePickedUnit(game, session, battle, picked, unitIndex);
            }
            else if ((session->cursor == battle_input_layout::fireCursor) ||
                     (session->cursor == battle_input_layout::shiftCursor))
            {
                targetBattleTile(game, session, x, y, column, row);
            }
            else if (!battleTile(session, x, y, &column, &row) || !orderMove(*game, {.x = column, .y = row}))
            {
                session->cursor = battle_input_layout::blockedCursor;
            }

            /* Restore the modifier cursor after any tile order, including movement with a spent
               launcher. */
            else
            {
                session->cursor = view.shifted ? battle_input_layout::shiftCursor : 0;
            }
        }
    }
    else if (input.type == EventType::Up)
    {
        pressBattleControl(game, session, battle, id);
    }

    return true;
}

} // namespace

void battleInput(Game * game, Input input)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();

    if ((input.type == EventType::Key) && input.controlHeld)
    {
        enterCheat(*game, input.key);
        return;
    }

    if (handleBattleExit(game, input, session, battle))
    {
        return;
    }

    if (input.type == EventType::Key)
    {
        handleBattleKey(game, input, session, battle);
    }
    else
    {
        if (!processBattleCursor(game, input, session, battle))
        {
            return;
        }
    }

    if (session->battle)
    {
        boundView(session);
    }
}
