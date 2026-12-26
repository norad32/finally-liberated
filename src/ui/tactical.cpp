#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/music.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#include <span>
#include <utility>

namespace tactical_layout
{

constexpr int titleMessage = 10016;
constexpr int selectionMessage = 0x274f;
constexpr int sharedSelectionMessage = 0x271f;
constexpr int reviewMessage = 10051;
constexpr int ordersMessage = 10030;
constexpr int maximumPercent = 85;
constexpr int speedLevels = 5;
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
constexpr unsigned alternateBank = 0x20000000U;
constexpr int firstBankHint = 0x271b;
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
constexpr int shiftPointer = 6;
constexpr int rangeHint = 0x2730;
constexpr int targetHint = 0x274d;
constexpr int firePointer = 5;
constexpr int fireHint = 0x2735;
constexpr int shadowPointer = 11;
constexpr int targetPointer = 10;
constexpr unsigned parked = 0x400000U;
constexpr int actionBlocked = 10061;
constexpr int moveBlocked = 10032;
constexpr int targetBlocked = 10036;
constexpr int boardingPointer = 7;
constexpr int labelBytes = 40;
constexpr int firstTerrain = 11000;
constexpr int terrainCost = 8;
constexpr int boardingHint = 0x272c;
constexpr int mapCommand = 1020;
constexpr int shootHint = 3011;
constexpr int fieldUnit = 3120;
constexpr unsigned offTheMap = unit_flag::inactive | unit_flag::cargo;
constexpr unsigned footprintPending = 0x20U;
constexpr int mapMs = 250;
constexpr int phaseMs = 200;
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

constexpr int transportError = 0x2750;
constexpr int blockedPointer = 9;
constexpr int heightStep = 16;
constexpr unsigned visible = 128U;

} // namespace tactical_layout

namespace tactical_id
{

constexpr int zoomIn = 1030;
constexpr int zoomOut = 1040;
constexpr int north = 2000;
constexpr int shoot = 3010;
constexpr int aim = 3020;
constexpr int transport = 3030;
constexpr int coverButton = 3040;
constexpr int hold = 3050;
constexpr int next = 3060;
constexpr int center = 3080;
constexpr int detachment = 3100;
constexpr int panel = 3110;
constexpr int finish = 3120;
constexpr int codexButton = 3130;
constexpr int optionsButton = 3180;
constexpr int structures = 3190;
constexpr int airStrike = 3200;
constexpr int speedButton = airStrike;
constexpr int rangeButton = 3210;
constexpr int undo = 3220;
constexpr int buttons = 26;

} // namespace tactical_id

/* A word wrapping onto the next line leaves the preceding space in the first row's
   measured width. */
namespace
{

bool turnMessages(const Game * game, Battle * battle)
{
    const Reader table = resource(game->session.messages.asFile(), "MouseMess");
    std::array<char, game_limits::messageBytes> text{};

    if (!message(table, tactical_layout::titleMessage, text.data(), sizeof text) ||
        !message(table,
                 game->shared_turn != 0 ? tactical_layout::sharedSelectionMessage : tactical_layout::selectionMessage,
                 battle->spent_question.data(),
                 sizeof battle->spent_question) ||
        !message(table, tactical_layout::reviewMessage, battle->field_question.data(), sizeof battle->field_question) ||
        !message(table, tactical_layout::ordersMessage, battle->player_format.data(), sizeof battle->player_format) ||
        (strncmp(battle->player_format.data(), "%s", 2) != 0))
    {
        return false;
    }

    const char * round = strchr(&battle->player_format.at(2), '%');

    if ((round == nullptr) || (strcmp(round, "%d") != 0))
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

            if (width > canvas::width * tactical_layout::maximumPercent / board::percent)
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

        if ((n == 0U) || (used + n + static_cast<size_t>(text.at(end) != 0) >= sizeof battle->end_question))
        {
            return false;
        }

        memcpy(&battle->end_question.at(used), &text.at(line), n);
        used += n;

        if (text.at(end) != 0)
        {
            battle->end_question.at(used++) = '\n';
        }

        line = end + strspn(&text.at(end), " ");
    }

    battle->end_question.at(used) = 0;
    return used != 0;
}

bool loadPanelControls(const Game * game, Battle * battle, Reader & reader, bool ork)
{
    for (int i = 0; i < tactical_id::buttons; i++)
    {
        if (i == 2)
        {
            for (int j = 0; j < tactical_layout::speedLevels; j++)
            {
                if ((dword(&reader) != 1) || (dword(&reader) != static_cast<unsigned>(tactical_id::speedButton + j + 1)))
                {
                    return false;
                }

                Rect * rect = &battle->speeds.at(j);
                rect->x = binary::signedDword(&reader);
                rect->y = binary::signedDword(&reader);
                rect->w = binary::signedDword(&reader);
                rect->h = binary::signedDword(&reader);

                if ((static_cast<unsigned>(rect->x) >= canvas::width) || (static_cast<unsigned>(rect->y) >= canvas::height) ||
                    (static_cast<unsigned>(rect->w) > canvas::width) || (static_cast<unsigned>(rect->h) > canvas::height))
                {
                    return false;
                }

                take(&reader, tactical_layout::headerBytes);
            }
        }

        Reader alternate = reader;

        if (!readButton(&battle->buttons.at(i), game->root, &reader) ||
            (ork && !readTacticalButton(&battle->ork_buttons.at(i), game->root, &alternate, true)))
        {
            return false;
        }
    }

    return true;
}

bool controls(const Game * game)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();
    Reader reader = resource(session->messages.asFile(), "Main");
    const bool ork =
        ((session->flags & match_flag::quickBattle) != 0) &&
        std::ranges::any_of(session->armies, [](const Army & army) { return army.human && (army.faction == faction_id::ork); });
    take(&reader, tactical_layout::dialogBytes);

    if (word(&reader) != tactical_id::buttons + tactical_layout::speedLevels)
    {
        return false;
    }

    if (!loadPanelControls(game, battle, reader, ork))
    {
        return false;
    }

    for (int i = 0; i < 2; i++)
    {
        Bitmap * art = &battle->arrows.at(i).art;

        if (!imageLoad(game->root, (i != 0) ? "bin/left.img" : "bin/right.img", art, false) ||
            (art->width != tactical_layout::buttonSize) || (art->height != tactical_layout::buttonSize) || (art->frames < 3))
        {
            return false;
        }
    }

    return imageLoad(game->root, "bin/grnvet.img", &battle->badges, false) &&
           (battle->badges.width == tactical_layout::badgeWidth) && (battle->badges.height == tactical_layout::badgeHeight) &&
           (battle->badges.frames == 4) && imageLoad(game->root, "tga/tactical.tga", &battle->background, true) &&
           (!ork || imageLoad(game->root, "tga/ork_tact.tga", &battle->ork_background, true));
}

} // namespace

void endBattle(Game * game)
{
    Battle * battle = game->session.battle.get();

    if (battle == nullptr)
    {
        return;
    }

    game->session.last_pending = battle->pending;

    for (int i = 0; i < game->session.count; i++)
    {
        stopMotionSound(game, &game->session.units.at(i));
    }

    battle->phase.cancel();
    battle->animation.cancel();
    battle->music.cancel();
    audio::fadeMusic(*game);
    freeSettings(&battle->settings);

    for (int i = 0; i < game->session.count; i++)
    {
        game->session.units.at(i).art = nullptr;
    }

    game->session.battle.reset();
}

namespace
{

int commandAt(const Game * game)
{
    if (game->session.map.fullWidth && (game->y < viewport::height))
    {
        return 0;
    }

    const Battle * battle = game->session.battle.get();

    for (int i = 0; i < tactical_layout::speedLevels; i++)
    {
        const Rect rect = battle->speeds.at(i);

        if ((game->x >= rect.x) && (game->x < rect.x + rect.w) && (game->y >= rect.y) && (game->y < rect.y + rect.h))
        {
            return tactical_id::speedButton + i + 1;
        }
    }

    const bool ork = game->session.armies.at(game->session.owner).faction == 1701;
    return buttonAt((ork ? battle->ork_buttons : battle->buttons).data(), tactical_id::buttons, game->x, game->y);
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

    auto & battle = *game.session.battle;
    const int previous = commandAt(&game);
    game.x = input.x;
    game.y = input.y;

    // Defer a new button's hint until the next hover poll, but keep the
    // lit frame when the pointer moves within the same button.
    if (onControls && (battle.key_hover == 0) && (previous != commandAt(&game)))
    {
        battle.key_hover = -1;
    }

    battle.shifted = binary::masked(input.key, pointer_button::pointerShift) != 0;
    battle.await_hover = true;
    return true;
}

bool panelHover(const Game * game)
{
    return !game->session.map.fullWidth && (game->session.review == 0) && (game->x >= viewport::mapLeft) &&
           (game->x < viewport::mapRight) && (game->y >= tactical_layout::panelY) && (game->y < tactical_layout::panelBottom);
}

bool fieldHover(const Game * game)
{
    const Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    return !session->map.fullWidth && (game->x >= viewport::mapLeft) && (game->x < viewport::mapRight) &&
           (game->y >= tactical_layout::orderY) && (game->y < tactical_layout::footerY) && (session->review == 0) &&
           ((unit->flags & unit_flag::shielded) != 0U) && (unit->unitType->shield_mode == 4);
}

/* Key the last overview cell by both view and pointer pixels. Following a shot can pan the
   map beneath a stationary pointer. */
namespace
{

bool battleCell(const Session * session, int x, int y, int * col, int * row)
{
    Battle * battle = session->battle.get();

    if (!battle->picked || (battle->pick_x != x) || (battle->pick_y != y))
    {
        battle->picked =
            pickCell(&session->map, session->left, session->top, session->zoom, x, y, &battle->pick_col, &battle->pick_row);

        if (!battle->picked)
        {
            return false;
        }

        battle->pick_x = x;
        battle->pick_y = y;
    }

    *col = battle->pick_col;
    *row = battle->pick_row;
    return true;
}

int panelWeaponRow(Session * session, int y, bool click, Unit * unit)
{
    if (y >= tactical_layout::bankBottom)
    {
        if ((unit->flags & unit_flag::shielded) != 0U)
        {
            return tactical_layout::bankHint;
        }

        if ((unit->flags & unit_flag::squad) != 0U)
        {
            return tactical_layout::lockedHint;
        }

        return ((unit->flags & unit_flag::aircraft) != 0U) ? tactical_layout::alternateHint : tactical_layout::defaultHint;
    }

    const UnitType * unitType = unit->unitType;
    const int row = (y - 24) / 8;

    if (std::cmp_greater_equal(row, unitType->count))
    {
        return 0;
    }

    const std::array<int, 4> first{0, unitType->split, unitType->mount.front(), unitType->mount.at(1)};
    int bank = 3;

    while ((bank > 0) && ((first.at(bank) == 0) || (row < first.at(bank))))
    {
        bank--;
    }

    if ((bank == 0) && (unitType->weapons.at(row) == -2))
    {
        return 0;
    }

    if (click && ((bank == 2) || (bank != session->battle->bank)))
    {
        if (bank == 2)
        {
            if (row == unitType->mount.front())
            {
                unit->flags &= ~tactical_layout::alternateBank;
            }
            else
            {
                unit->flags |= tactical_layout::alternateBank;
            }
        }

        session->battle->bank = bank;

        if (session->battle->range == 2)
        {
            updateRange(session);
        }
    }

    return tactical_layout::firstBankHint + bank;
}

/* Each weapon row belongs to the last bank starting at or before it. Re-selecting the
   third bank can change its active mount. */
int panelRow(Session * session, int x, int y, bool click)
{
    Unit * unit = &session->units.at(session->selected);

    if ((y < tactical_layout::headerHeight) || ((y < tactical_layout::nameOffset) && (x < tactical_layout::nameX)))
    {
        return tactical_layout::unitHint;
    }

    if (y < tactical_layout::nameOffset)
    {
        return tactical_layout::nameHint;
    }

    if (y >= tactical_layout::footerOffset)
    {
        return tactical_layout::footerHint;
    }

    if (y >= tactical_layout::orderOffset)
    {
        if ((unit->flags & unit_flag::shielded) == 0U)
        {
            return tactical_layout::orderHint;
        }

        return unit->unitType->shield_mode == 4 ? tactical_layout::reviewHint : tactical_layout::statusHint;
    }

    return panelWeaponRow(session, y, click, unit);
}

/* A damageable structure is an implicit ground target. Shift requests the same order on
   empty terrain. Range uses the first mount. */
bool cellHint(Game * game, int x, int y, Reader text)
{
    Session * session = &game->session;
    const Battle * battle = session->battle.get();
    const Unit * unit = &session->units.at(session->selected);

    if ((session->review != 0) || battle->no_selection || (unit->uses == 0))
    {
        return false;
    }

    int bank = battle->bank;
    const WeaponProfile profile = weaponProfile(unit, &bank);

    if (!profile.indirect || (bank != battle->bank))
    {
        return false;
    }

    const Weapon * weapon = unitWeapon(unit, profile.first);

    if (weapon == nullptr)
    {
        return false;
    }

    const bool structure = findDamageable(&session->map, x, y) != nullptr;

    if (!structure && !battle->shifted)
    {
        return false;
    }

    const int d = staggeredDistance(unit->position.x, unit->position.y, x, y);

    if (!weaponReaches(weapon, d))
    {
        session->pointer = tactical_layout::shiftPointer;
        message(text,
                std::cmp_greater(d, weapon->range) ? tactical_layout::rangeHint : tactical_layout::targetHint,
                game->notice.data(),
                sizeof game->notice);
    }
    else
    {
        session->pointer = tactical_layout::firePointer;

        if (structure)
        {
            message(text, tactical_layout::fireHint, game->notice.data(), sizeof game->notice);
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

    if ((hit == unit) && ((unit->flags & unit_flag::aircraft) != 0U))
    {
        session->pointer = picked->shadow ? tactical_layout::shadowPointer : tactical_layout::targetPointer;
        return true;
    }

    if ((hit->side != session->owner) && (unit->side == session->owner) && (session->review == 0))
    {
        const bool contact = inContact(unit, hit);

        if (contact || (session->battle->shifted && (unit->movement != 0) && ((unit->flags & tactical_layout::parked) == 0U)))
        {
            session->pointer = 3;
            text::write(game->notice,
                        "%sMelee %s at %+d vs %+d (+%dx bonus for previous attacks.)",
                        contact ? "" : "Move to ",
                        hit->unitType->name.data(),
                        closeCombatRating(unit).score,
                        closeCombatRating(hit).score,
                        hit->engagements);
            return true;
        }

        int bank = session->battle->bank;
        const WeaponProfile profile = weaponProfile(unit, &bank);

        if (profile.end <= profile.first)
        {
            return true;
        }

        const int distance = staggeredDistance(unit->position.x, unit->position.y, hit->position.x, hit->position.y);
        int reason = 0;

        if (distance < profile.minimum)
        {
            reason = tactical_layout::actionBlocked;
        }
        else if (distance > profile.maximum)
        {
            reason = tactical_layout::moveBlocked;
        }
        else if (!profile.indirect && !lineOfSight(&session->map,
                                                   unit->position.x,
                                                   unit->position.y,
                                                   sightHeight(*unit),
                                                   hit->position.x,
                                                   hit->position.y,
                                                   sightHeight(*hit)))
        {
            reason = tactical_layout::targetBlocked;
        }

        if (reason != 0)
        {
            message(text, reason, game->notice.data(), sizeof game->notice);
            session->pointer = tactical_layout::shiftPointer;
        }
        else
        {
            text::write(game->notice,
                        "Fire %s at %s (%d%% chance of hit)",
                        unit->unitType->name.data(),
                        hit->unitType->name.data(),
                        hitChance(session, unit, hit, profile.first));
            session->pointer = tactical_layout::firePointer;
        }

        return true;
    }

    if (session->battle->boarding)
    {
        session->pointer = tactical_layout::boardingPointer;
    }

    text::write(game->notice,
                "Select %s, Company %c, Detachment %d",
                hit->unitType->name.data(),
                'A' + session->armies.at(hit->side).company.at(hit->detachment),
                session->armies.at(hit->side).slots.at(hit->detachment));

    return false;
}

bool hintCell(Game * game, Session * session, const Unit * unit, int col, int row, const Reader & text)
{
    if (cellHint(game, col, row, text))
    {
        return true;
    }

    const Cell * cell = mapCell(&session->map, col, row);
    std::array<char, tactical_layout::labelBytes> label{};

    if ((unit->movement == 0) || unit->covered)
    {
        if (message(text, tactical_layout::firstTerrain + board::terrainKind(cell->terrain), label.data(), sizeof label))
        {
            text::write(game->notice, "(%d, %d) - Terrain type: %s", col, row, label.data());
        }

        return true;
    }

    const int movePointer = session->moveInFormation ? 2 : 1;
    session->pointer = !withinMovement(session, col, row) ? tactical_layout::terrainCost : movePointer;

    if (message(text, tactical_layout::firstTerrain + board::terrainKind(cell->terrain), label.data(), sizeof label))
    {
        text::write(game->notice, "Move %s to %d, %d (%s terrain)", unit->unitType->name.data(), col, row, label.data());
    }

    return false;
}

void adjustHint(Session * session, int & id)
{
    if (id == tactical_id::detachment)
    {
        id += static_cast<int>(session->moveInFormation);
    }

    if (id == tactical_id::rangeButton)
    {
        id += session->battle->range;
    }
}

void hint(Game * game)
{
    Session * session = &game->session;
    const Unit * unit = &session->units.at(session->selected);
    const int x = game->x;
    const int y = game->y;
    int col{};
    int row{};
    session->battle->hide_hint = false;
    session->battle->await_hover = false;
    session->battle->rejectedOrderHint = false;
    session->pointer = 0;
    game->notice.front() = 0;
    const Reader text = resource(session->messages.asFile(), "MouseMess");

    if (panelHover(game))
    {
        const int id = panelRow(session, x, y - 190, false);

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
    else if ((x < session->map.viewWidth()) && (y < viewport::height) && session->battle->boarding)
    {
        session->pointer = tactical_layout::boardingPointer;
        message(text, tactical_layout::boardingHint, game->notice.data(), sizeof game->notice);
    }
    else if ((x < session->map.viewWidth()) && (y < viewport::height) && battleCell(session, x, y, &col, &row))
    {
        if (hintCell(game, session, unit, col, row, text))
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
            id = tactical_layout::mapCommand;
        }

        std::array<char, game_limits::messageBytes> buf{};

        if (!message(text, id, buf.data(), sizeof buf))
        {
            return;
        }

        char * slot = strstr(buf.data(), "%s");

        if (slot == nullptr)
        {
            strcpy(game->notice.data(), buf.data());
        }
        else if ((id >= tactical_id::north) && (id < tactical_id::north + board::directions))
        {
            *slot = 0;
            text::write(game->notice,
                        "%.40s%s%.40s",
                        buf.data(),
                        unit->unitType->name.data(),
                        &buf.at(static_cast<size_t>(slot - buf.data()) + 2));
        }
        else if (id == tactical_id::shoot)
        {
            message(text, tactical_layout::shootHint, game->notice.data(), sizeof game->notice);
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

        if ((mapCell(&session->map, unit->position.x, unit->position.y) == nullptr) ||
            (!session->restored && isHuman(*session, unit->side) &&
             ((unit->flags & (unit_flag::cargo | unit_flag::destroyed)) == 0U)))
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
        if (session->units.at(i).unitType->key == tactical_layout::fieldUnit)
        {
            battle->fields = true;
        }
    }

    battle->scores.allocate(static_cast<size_t>(session->map.width) * session->map.height);
    battle->influence = createSight(session->map.width, session->map.height);

    if (!battle->scores || !battle->influence || !turnMessages(game, battle) || !controls(game) || !loadWalk(game))
    {
        endBattle(game);
        return false;
    }

    return true;
}

namespace
{

void flashTarget(Session * session, const Unit * unit)
{
    auto & battle = *session->battle;
    const Unit * foe = &session->units.at(unit->target);
    const Position target = foe->position;
    int ox = 0;
    int oy = 0;

    if ((foe->flags & unit_flag::squad) != 0U)
    {
        memberOffset(foe, 4, &ox, &oy);
    }

    battle.target_x = (target.x * board::tilePixels) + ox;
    battle.target_y = groundY(&session->map, target) + oy;
    battle.target_frame = battle.target_delay = 0;
    battle.target_cycles = 3;
}

} // namespace

// Mark the target only if the unit had none and finds one by itself.
void battle_view::aimSelected(Session & session)
{
    Unit & unit = session.units.at(session.selected);
    const bool aimed = unit.target >= 0;
    chooseTarget(&session, &unit, false);

    if (!aimed && (unit.target >= 0))
    {
        flashTarget(&session, &unit);
    }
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

/* Cycle in roster order, skipping passengers, parked or spent units. On a restored null
   selection the search starts at the head. */
int eligibleUnit(const Session * session, int previous, bool shared)
{
    int i = previous;

    for (int n = 0; n < session->count; n++)
    {
        i = (i + 1) % session->count;
        const Unit * unit = &session->units.at(i);

        if (shared &&
            (((session->armies.at(unit->side).detachmentFlags.at(unit->detachment) & tactical_layout::visible) != 0U) ||
             ((session->action_mode == 1) && (previous >= 0) && (unit->detachment != session->units.at(previous).detachment))))
        {
            continue;
        }

        if ((unit->side == session->owner) && ((unit->flags & tactical_layout::offTheMap) == 0U) &&
            ((unit->movement != 0) || (unit->uses != 0)))
        {
            return i;
        }
    }

    return -1;
}

} // namespace

namespace
{

void prepareBattlePoses(Game * game, Session * session)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);
        unit->position.facing = board::standing(board::heading(unit->position.facing));

        if (!session->restored)
        {
            unit->route.goal = unit->position;

            /* Stamp the deployment footprint again to mark overlapping secondary cells for repair. */
            if (((unit->unitType->flags & unit_type_flag::wide) != 0U) &&
                (unit->unitType->facing.at(board::heading(unit->position.facing)) != 0U))
            {
                unit->flags |= tactical_layout::footprintPending;
            }
        }

        std::array<std::array<int8_t, 2>, board::squadMembers> deployed{};
        memcpy(deployed.data(), unit->scatter.data(), sizeof deployed);
        scatterSquadMembers(unit, &game->rng);

        /* Keep the next SET frame if the action and anchor are unchanged. The stopped clock has
           not painted a frame yet. */
        for (int j = 0; j < board::squadMembers; j++)
        {
            unit->next_pose.at(j) = session->painted && ((unit->flags & unit_flag::squad) != 0U) &&
                                    (memcmp(deployed.at(j).data(), unit->scatter.at(j).data(), 2) == 0);
        }
    }

    /* Finish all squad jitter before rolling movement allowances. Both draw from the same
       random stream. */
    if (!session->restored)
    {
        for (int i = 0; i < session->count; i++)
        {
            refreshAllowance(&session->units.at(i), session->round, &game->rng);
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
    const bool select = !session->restored || b->no_selection;
    const bool cycle =
        session->restored ? b->no_selection : (session->units.at(session->selected).flags & unit_flag::destroyed) != 0U;

    if (cycle && (session->turn == session->owner))
    {
        const int index = eligibleUnit(session, -1, game->shared_turn != 0);

        if (index >= 0)
        {
            session->selected = index;
            b->bank = weapon_bank::selection(session->units.at(index).uses);
            b->no_selection = false;
        }
    }

    if (select && !b->no_selection && (session->turn == session->owner))
    {
        battle_view::aimSelected(*session);
        selectionSound(game, &session->units.at(session->selected), true);
    }

    if (!session->restored)
    {
        session->show_hint = session->force_count != 0;
    }

    const Position first = session->units.at(session->selected).position;

    /* A computer opening starts without a selection. The overview stays at its origin until a
       unit outside that viewport needs tracking. */
    if (b->no_selection || ((session->turn != session->owner) && !session->restored))
    {
        b->no_selection = true;
        session->left = session->top = 0;
    }
    else
    {
        centerView(session, first.x, first.y);
    }
}

} // namespace

void enterBattle(Game * game)
{
    Session * session = &game->session;
    session->edgeTicks = 0;
    session->pointerOnMap = false;
    Battle * b = session->battle.get();
    session->deploy_timer.cancel();
    session->overview_timer.cancel();
    session->flags &= ~(match_flag::deployment | match_flag::tacticalSave);
    session->moveInFormation = false;

    if (!session->restored)
    {
        session->round = 1;
        session->selected = 0;
        session->zoom = board::fullZoom;
    }

    b->speed = 2;
    /* Each placement adds to the delay after deployment resets it. The first animation
       callback can release an immediate handover before the phase timer shows the next-player
       dialog. */
    b->delay = session->placement_progress;
    session->placement_progress = 0;

    if (b->fields)
    {
        rebuildFields(session);
    }

    b->lastUnitIndex = -1;

    if ((session->flags & (match_flag::quickBattle | match_flag::defense)) == 0)
    {
        session->armies.front().faction = session->side;
        session->armies.at(1).faction = session->side + 1;

        if (session->force_count == 0)
        {
            session->armies.front().companies = 1;
        }

        session->armies.at(1).companies = battleRegion(session)->enemy.companies;
    }

    b->bank = session->saved_bank;
    b->repaint = true;
    b->speed_button = 1;

    if (session->restored && (game->picker.owners || fieldHover(game)))
    {
        b->key_hover = tactical_id::zoomIn;
    }

    // In Quick Battle, buildings and trees still react to the allies seen during deployment.
    if (!session->restored && ((session->flags & match_flag::quickBattle) == 0))
    {
        ownerVisibility(session, binary::bit(session->army_count) - 1);
    }

    checkStructures(session);

    // Win32 skips passengers and spent launchers in the sprite scan. Both
    // carry the embarked bit and keep their saved sightings on reload.
    for (int i = session->count - 1; i >= 0; i--)
    {
        Unit & unit = session->units.at(i);

        if ((unit.flags & unit_flag::embarked) == 0U)
        {
            scanVisibility(session, &unit);
        }
    }

    for (int i = 0; i < session->map.width * session->map.height; i++)
    {
        session->map.cells.at(i).outside = false;
    }

    const Region * region = battleRegion(session);

    for (unsigned i = 0; i < region->objective_count; i++)
    {
        if (!session->restored && ((session->flags & match_flag::quickBattle) == 0))
        {
            session->objective_owner.at(i) = -1;
        }

        const int x = static_cast<int32_t>(region->objectives.at(i).front());
        const int y = static_cast<int32_t>(region->objectives.at(i).at(1));

        if (mapCell(&session->map, x, y) != nullptr)
        {
            session->map.cells.at((x * session->map.height) + y + map_limits::rowBias).objective = true;
        }
    }

    prepareBattleUnits(game, session, b);

    boundView(session);
    game->timers.schedule(session->overview_timer, &session->map, tactical_layout::mapMs, game->now);
    game->timers.schedule(b->phase, b, tactical_layout::phaseMs, game->now);
    game->timers.schedule(b->animation, b, tactical_layout::animationMs, game->now);
    /* The playlist keeps a one-second timer even at zero volume. */
    startTrack(game, game->playlist.at(game->track_index));
    game->timers.schedule(b->music, game->playlist.data(), tactical_layout::listMs, game->now);
    game->screen = Screen::Battle;
    game->pressed = 0;

    if (session->turn == session->owner)
    {
        hint(game);
    }
    else
    {
        session->pointer = 0;
        b->local_direction = -1;
        b->hide_hint = true;
    }
}

namespace
{

bool reviewing(const Session * session)
{
    return (session->turn == session->owner) && (session->review != 0) && !isHotseat(*session) &&
           ((session->battle->pending == field_action::handover) || (session->battle->pending == field_action::withdraw));
}

void drawUnitStatus(Game * game, bool dismissed);

void drawScores(const Game * game, Session * session, Surface * out, std::array<char, tactical_layout::captionBytes> & text)
{
    for (int i = 0; i < session->army_count; i++)
    {
        int score = session->armies.at(i).points;
        /* The victory prompt covers the last painted scores. An army whose last aircraft just
           parked can already have zero points. */
        const bool parked = !session->battle->no_selection && (session->units.at(session->selected).recall_frame != 0) &&
                            (session->units.at(session->selected).side == i);

        if (((isHotseat(*session) || (session->owner != 0) || parked) && (game->screen == Screen::Vanquished)) ||
            (((session->owner != 0) || parked) && reviewing(session)) ||
            ((game->screen == Screen::Battle) &&
             ((isHotseat(*session) ? session->turn : static_cast<int>(session->turn != session->owner)) != 0) &&
             ((session->battle->pending == field_action::handover) || (session->battle->pending == field_action::withdraw))))
        {
            score = session->battle->displayed_score.at(i);
        }

        text::write(text, "%d", score);
        paintText(out,
                  session->small_font.asFile(),
                  text.data(),
                  tactical_layout::scoreX + (i % 2 * tactical_layout::scorePitch) -
                      textWidth(session->small_font.asFile(), text.data()),
                  tactical_layout::scoreY + (i / 2 * tactical_layout::scoreRow),
                  palette::armies.at(i));
    }
}

// The victory prompt opens before the panel changes to the next army.
bool keepsRemotePanel(const Session & session)
{
    return session.battle->outgoing != session.owner;
}

bool drawTurnStatus(Game * game,
                    Session * session,
                    Surface * out,
                    std::array<char, tactical_layout::captionBytes> & text,
                    bool dismissed)
{
    const Reader table = resource(session->messages.asFile(), "MouseMess");

    if (message(table, tactical_layout::ownerMessage, text.data(), sizeof text))
    {
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::titleY, palette::light);
    }

    const bool current = (session->turn != session->owner) && (game->screen != Screen::Vanquished);
    const int side = current ? session->turn : session->battle->outgoing.value_or(previousArmy(*session, session->turn));
    paintText(out,
              game->font.asFile(),
              session->armies.at(side).commander.data(),
              tactical_layout::textX,
              tactical_layout::nameY,
              palette::armies.at(side));

    if (message(table, tactical_layout::scoreMessage, text.data(), sizeof text))
    {
        paintText(out,
                  session->small_font.asFile(),
                  text.data(),
                  tactical_layout::textX,
                  tactical_layout::scoreTitleY,
                  palette::light);
    }

    for (int i = 0; i < session->army_count; i++)
    {
        text::write(text, "%d", session->armies.at(i).points);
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
                  tactical_layout::columnX + (tactical_layout::columnPitch * (i % 2)) - width,
                  tactical_layout::valueY + (i / 2 * tactical_layout::remoteScoreRow),
                  palette::armies.at(i));
    }

    text::write(text, "Turn %d", session->round);
    paintText(out, game->font.asFile(), text.data(), tactical_layout::textX, tactical_layout::totalY, palette::light);

    /* Closing the modal restores only its saved rectangle. A remote
       label may extend beyond the right edge of the announcement. */
    if (dismissed)
    {
        int right = game->prompt.x + game->prompt.w;

        if (right <= viewport::mapLeft)
        {
            return true;
        }

        right = std::min(right, tactical_layout::panelRight);

        std::array<std::array<uint16_t, tactical_layout::panelWidth>, tactical_layout::panelHeight> edge{};
        const size_t bytes = (628 - right) * sizeof(uint16_t);

        for (int j = 0; j < tactical_layout::panelHeight; j++)
        {
            memcpy(edge.at(j).data(), &out->pixels.at(tactical_layout::panelY + j).at(right), bytes);
        }

        fill(out,
             Rect{
                 .x = viewport::mapLeft,
                 .y = tactical_layout::panelY,
                 .w = tactical_layout::panelWidth,
                 .h = tactical_layout::panelHeight,
             },
             palette::paper);

        if (!session->battle->no_selection)
        {
            drawUnitStatus(game, true);
        }

        for (int j = 0; j < tactical_layout::panelHeight; j++)
        {
            memcpy(&out->pixels.at(tactical_layout::panelY + j).at(right), edge.at(j).data(), bytes);
        }
    }

    return false;
}

void drawStatus(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    std::array<char, tactical_layout::captionBytes> text{};
    fill(out,
         Rect{
             .x = tactical_layout::scoreLeft,
             .y = tactical_layout::scoreTop,
             .w = tactical_layout::scoreWidth,
             .h = tactical_layout::scoreHeight,
         },
         palette::paper);

    drawScores(game, session, out, text);

    fill(out,
         Rect{
             .x = viewport::mapLeft,
             .y = tactical_layout::panelY,
             .w = tactical_layout::panelWidth,
             .h = tactical_layout::panelHeight,
         },
         palette::paper);
    const bool dismissed = (game->screen == Screen::Battle) && reviewing(session);

    if (session->battle->no_selection && (session->review != 0) && (game->screen != Screen::Vanquished) && !dismissed)
    {
        return;
    }

    if ((session->battle->pending == field_action::withdraw) || (session->battle->pending == field_action::turnEffects))
    {
        const int id = session->battle->pending == field_action::turnEffects ? 0x275a : 0x275b;

        if (!message(resource(session->messages.asFile(), "MouseMess"), id, text.data(), sizeof text))
        {
            return;
        }

        char * last = strrchr(text.data(), ' ');

        if ((last != nullptr) && (textWidth(game->font.asFile(), text.data()) > tactical_layout::panelWidth))
        {
            *last = 0;
            paintText(out,
                      game->font.asFile(),
                      &text.at(static_cast<size_t>(last - text.data()) + 1),
                      tactical_layout::textX,
                      tactical_layout::secondLine,
                      palette::light);
        }

        paintText(out, game->font.asFile(), text.data(), tactical_layout::textX, tactical_layout::detailY, palette::light);
        return;
    }

    /* The announcement covers the remote panel before the new local selection takes effect. */
    const bool remote = game->screen == Screen::Vanquished
                            ? keepsRemotePanel(*session)
                            : (session->turn != session->owner) &&
                                  ((game->screen != Screen::Battle) || (session->battle->pending != field_action::handover));

    if (dismissed || remote)
    {
        if (drawTurnStatus(game, session, out, text, dismissed))
        {
            return;
        }

        return;
    }

    drawUnitStatus(game, false);
}

void formatAllowance(std::span<char> text, const UnitType & type, int movement, int uses)
{
    const int first = weapon_bank::value(uses, 0);
    const int second = weapon_bank::value(uses, 1);
    const int third = weapon_bank::value(uses, 2);
    const int fourth = weapon_bank::value(uses, 3);

    if (type.mount.back() != 0)
    {
        if (type.mount.front() != 0)
        {
            text::write(text, "%d move, %d/%d/%d/%d fire", movement, first, second, third, fourth);
        }
        else
        {
            text::write(text, "%d move, %d/%d/%d fire", movement, first, second, fourth);
        }
    }
    else if (type.mount.front() != 0)
    {
        // A launcher with an empty first slot displays only the third bank.
        if (type.weapons.front() == -2)
        {
            text::write(text, "%d move, %d fire", movement, third);
        }
        else
        {
            text::write(text, "%d move, %d/%d/%d fire", movement, first, second, third);
        }
    }
    else if (type.split != 0)
    {
        text::write(text, "%d move, %d/%d fire", movement, first, second);
    }
    else
    {
        text::write(text, "%d move, %d fire", movement, first);
    }
}

void drawMovementStatus(Session * session,
                        Surface * out,
                        const Unit * unit,
                        const UnitType * unitType,
                        int movement,
                        int uses,
                        std::array<char, tactical_layout::captionBytes> & text)
{
    if (session->force_count != 0)
    {
        const int rank = detachmentExperience(session, unit->side, unit->detachment);
        const int base = session->armies.at(unit->side).faction == 1700 ? 0 : 2;

        if (rank != 1)
        {
            blit(out,
                 &session->battle->badges,
                 base + static_cast<int>(rank == 2),
                 viewport::mapLeft,
                 tactical_layout::panelY,
                 true);
        }
    }

    const int slot = session->armies.at(unit->side).slots.at(unit->detachment);
    text::write(
        text, "%c%d %s", 'A' + session->armies.at(unit->side).company.at(unit->detachment), slot, unitType->name.data());
    paintText(out, session->small_font.asFile(), text.data(), tactical_layout::nameX, tactical_layout::titleY, palette::white);
    formatAllowance(text, *unitType, movement, uses);
    paintText(out, session->small_font.asFile(), text.data(), tactical_layout::nameX, tactical_layout::nameY, palette::white);
    const std::array<int, 4> slots = {{0, unitType->split, unitType->mount.front(), unitType->mount.back()}};
    int bank = 0;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        for (int j = 1; j < 4; j++)
        {
            if ((i != 0) && (slots.at(j) == i))
            {
                bank = j;
            }
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            continue;
        }

        int ink = bank == session->battle->bank ? palette::light : palette::white;

        if (weapon_bank::value(uses, bank) == 0)
        {
            ink = palette::disabled(ink);
        }

        const int quantity = ((unit->flags & 0x800U) != 0U) ? unit->quantity.at(i) : unitType->first.at(i);
        text::write(text, "%d %s", quantity, weapon->name.data());
        paintText(out,
                  session->small_font.asFile(),
                  text.data(),
                  tactical_layout::textX,
                  tactical_layout::detailY + (i * tactical_layout::linePitch),
                  ink);
    }
}

void drawDefenseStatus(bool dismissed,
                       Session * session,
                       Surface * out,
                       const Unit * unit,
                       const UnitType * unitType,
                       std::array<char, tactical_layout::captionBytes> & text)
{
    if ((unit->flags & unit_flag::shielded) != 0U)
    {
        text::write(text, "%d/%d hits/Move ", unitType->limit - unit->damage, unitType->limit);
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::statusY, palette::light);
        int x = tactical_layout::textX + textWidth(session->small_font.asFile(), text.data());

        for (int i = 0; i < 2; i++)
        {
            const bool disabled = (unit->disabled_slots & (0x8000U >> static_cast<unsigned>(i))) != 0U;
            const char * status = disabled ? "XX" : "OK";
            paintText(out,
                      session->small_font.asFile(),
                      status,
                      x,
                      tactical_layout::statusY,
                      disabled ? palette::light : palette::white);

            if (i == 0)
            {
                x += textWidth(session->small_font.asFile(), status);
                paintText(out, session->small_font.asFile(), "/Sys ", x, tactical_layout::statusY, palette::light);
                x += textWidth(session->small_font.asFile(), "/Sys ");
            }
        }
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        int count = 0;

        for (int i = 0; i < board::squadMembers; i++)
        {
            count += static_cast<int>(!(unit->rolls.at(i) == 0U));
        }

        text::write(text, "%d/5 team members", count);
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::statusY, palette::light);
    }
    else if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        const int height = (unit->flight_delta != 0) ? unit->flight_start : unit->altitude;
        text::write(text, "Height %d", height / board::elevationStep);
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::statusY, palette::light);
    }

    const int losses =
        lossPercent(dismissed ? session->battle->review_losses : session->armies.at(unit->side).losses.at(unit->detachment),
                    session->armies.at(unit->side).baseline.at(unit->detachment));

    if (((unit->flags & unit_flag::shielded) != 0U) && (unitType->capacity != 0U))
    {
        const int up = unit->capacity - unit->shields_down;

        if (losses != 0)
        {
            text::write(text, "%d/%d Shlds/%d%% Suppress", up, unit->capacity, losses);
        }
        else
        {
            text::write(text, "%d/%d Shields", up, unit->capacity);
        }

        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::orderY, palette::light);
    }
    else if (losses != 0)
    {
        text::write(text, "%d%% Suppression", losses);
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::orderY, palette::light);
    }
}

void drawUnitStatus(Game * game, bool dismissed)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    const Unit * unit = &session->units.at(session->selected);
    const UnitType * unitType = unit->unitType;
    const int movement = dismissed ? session->battle->review_movement : unit->movement;
    const int uses = dismissed ? session->battle->review_uses : unit->uses;
    std::array<char, tactical_layout::captionBytes> text{};
    Image icon = game->unit_icons.asImage();
    icon.frames = icon.height / tactical_layout::iconSide;
    icon.height = tactical_layout::iconSide;
    blit(out, &icon, art::iconIndex(unitType->icon), viewport::mapLeft, tactical_layout::panelY, false);

    /* Green and veteran badges share the portrait's origin. The opening preset explicitly
       promotes all its recruits to regular. */
    drawMovementStatus(session, out, unit, unitType, movement, uses, text);

    drawDefenseStatus(dismissed, session, out, unit, unitType, text);

    /* Count passengers only on panel refresh. Disembarking disables undo but leaves the
       displayed count stale until reselection. */
    Battle * battle = session->battle.get();

    if (battle->passengerPanelUnit != session->selected + 1)
    {
        battle->passengerPanelUnit = session->selected + 1;
        battle->displayedPassengerCount = 0;

        if ((unit->side == session->owner) && ((unitType->flags & unit_type_flag::transport) != 0U))
        {
            for (int i = 0; i < session->count; i++)
            {
                battle->displayedPassengerCount += static_cast<int>(session->units.at(i).transportId == unit->id);
            }
        }
    }

    if (battle->displayedPassengerCount != 0)
    {
        text::write(text, "Transporting %d Unit(s).", battle->displayedPassengerCount);
        paintText(
            out, session->small_font.asFile(), text.data(), tactical_layout::textX, tactical_layout::footerY, palette::light);
    }
}

} // namespace

namespace
{

void restoreExposedArea(Game * game, const Session * session, Battle * battle)
{
    const Rect rect = battle->exposed;

    const int viewWidth = session->map.viewWidth();

    if (!battle->repaint && (rect.w != 0) && (rect.x < viewWidth))
    {
        const int width = std::min(viewWidth - rect.x, rect.w);

        for (int y = rect.y; (y < rect.y + rect.h) && (y < viewport::height); y++)
        {
            memcpy(std::span{battle->map_pixels.at(y)}.subspan(rect.x).data(),
                   std::span{game->surface.pixels.at(y)}.subspan(rect.x).data(),
                   width * sizeof(uint16_t));
        }
    }

    battle->exposed = Rect{};

    /* Commands update controls immediately. Sprite changes are presented
       on the next animation tick, even if several commands intervene. */
    for (int y = 0; y < viewport::height; y++)
    {
        if (battle->repaint)
        {
            std::copy_n(game->surface.pixels.at(y).data(), viewWidth, battle->map_pixels.at(y).data());
        }
        else
        {
            std::copy_n(battle->map_pixels.at(y).data(), viewWidth, game->surface.pixels.at(y).data());
        }
    }

    if (battle->repaint && !battle->zoom_changed && battle->refresh_hint && (game->screen == Screen::Battle))
    {
        if ((session->pointer != tactical_layout::targetPointer) && (session->pointer != tactical_layout::shadowPointer))
        {
            hint(game);
        }

        battle->route_preview = false;
        battle->refresh_hint = false;
    }
}

void selectCompassFrame(const Session * session,
                        const Battle * battle,
                        const Unit * unit,
                        bool detached,
                        bool remote,
                        bool restore,
                        int id,
                        int & frame)
{
    int facing = (battle->pending == field_action::moving) || (battle->pending >= field_action::firstBank)
                     ? battle->panel_direction
                     : board::heading(unit->position.facing);

    if (unit->route.turning && (unit->route.count != 0) && !unit->route.active)
    {
        if (battle->pending == 0)
        {
            facing = unit->undo.valid ? battle->panel_direction : unit->route.heading;
        }
        else if (battle->pending == field_action::handover)
        {
            facing = battle->local_direction;
        }
    }

    if (remote || (detached && !restore))
    {
        facing = battle->local_direction;
    }
    else if (battle->no_selection && (session->review != 0))
    {
        facing = 0;
    }

    if (((facing >= 0) && (id == tactical_id::north + facing)) || ((id == tactical_id::detachment) && session->moveInFormation))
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
    if (id == tactical_id::rangeButton)
    {
        frame += 3 * battle->range;
    }

    if (id == tactical_id::undo)
    {
        bool enabled = unit->undo.valid;

        /* With no visible opponent, keep the outgoing local button
           state, including any movement still eligible for undo. */
        if (remote && battle->no_selection)
        {
            enabled = battle->local_undo;
        }

        if (remote && (battle->local_direction < 0))
        {
            enabled = true;
        }

        if (((battle->pending == field_action::handover) || (battle->pending == field_action::withdraw)) &&
            (game->screen == Screen::Battle))
        {
            enabled = battle->local_undo;
        }

        if (!enabled ||
            ((battle->pending == field_action::moving) && unit->route.turning && (unit->movement == unit->undo.movement)))
        {
            frame = 3;
        }
    }

    if (restore)
    {
        if ((id < tactical_id::north) || (id >= tactical_id::north + board::directions))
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
    if ((session->painted || session->show_hint) && !battle->hide_hint &&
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
                       Battle * battle,
                       const Unit * unit,
                       bool ork,
                       int hover,
                       bool detached)
{
    for (int i = 0; i < tactical_id::buttons * (detached ? 2 : 1); i++)
    {
        /* The remote panel keeps the compass in dialog traversal order. The local panel repaints
           in ascending control ID order. */
        const bool remote = ((session->turn != session->owner) && (session->review == 0) &&
                             ((battle->pending != field_action::handover) || (game->screen != Screen::Battle))) ||
                            ((game->screen == Screen::Vanquished) && keepsRemotePanel(*session));
        const bool restore = i >= tactical_id::buttons;
        const bool reverse = detached || (remote && (battle->pending != field_action::withdraw) &&
                                          (battle->pending != field_action::turnEffects));
        const int initial = reverse ? tactical_id::buttons - 1 - i : i;
        const int index = restore ? i - tactical_id::buttons : initial;
        const Button * button = &(ork ? battle->ork_buttons : battle->buttons).at(index);

        if (session->map.fullWidth && (button->rect.y < viewport::height))
        {
            continue;
        }

        const int id = button->command;
        int frame = game->pressed == id ? 2 : static_cast<int>(hover == id);
        selectCompassFrame(session, battle, unit, detached, remote, restore, id, frame);

        if ((id == tactical_id::panel) && session->map.fullWidth && (frame != 2))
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
    const Unit * unit = &session->units.at(session->selected);
    const bool ork = session->armies.at(session->owner).faction == 1701;
    blit(&game->surface, ork ? &battle->ork_background : &battle->background, 0, 0, 0, false);
    drawBattleTerrain(game);
    drawSprites(game);
    /* Exposing a modal rectangle flushes the current sprite runs inside
       the rectangle even if the next animation tick is not yet due. */
    restoreExposedArea(game, session, battle);

    battle->repaint = false;
    int hover = game->screen == Screen::Battle ? commandAt(game) : 0;

    if ((game->screen == Screen::Battle) && (battle->key_hover != 0))
    {
        hover = battle->key_hover;
    }

    const bool detached = reviewing(session);

    /* The dialog restores the covered part of the compass in local
       radio order. The uncovered rows still have the remote paint order. */
    battle->displayedHover = hover;
    drawPanelControls(game, session, battle, unit, ork, hover, detached);

    if (session->map.fullWidth)
    {
        drawBattleHint(game, session, battle);
        return;
    }

    for (int i = 0; i < tactical_layout::speedLevels; i++)
    {
        fill(&game->surface,
             battle->speeds.at(i),
             battle->speed_button == i + 1 ? tactical_layout::activeSpeed : tactical_layout::inactiveSpeed);
    }

    drawStatus(game);

    drawBattleHint(game, session, battle);
}

namespace
{

void orderError(Game * game, int messageId)
{
    const Session * session = &game->session;
    Battle * battle = session->battle.get();

    if (messageId != 0)
    {
        if (!message(resource(session->messages.asFile(), "MouseMess"),
                     messageId,
                     battle->order_error.data(),
                     sizeof battle->order_error))
        {
            return;
        }
    }
    else
    {
        strcpy(battle->order_error.data(), game->disabled.data());
    }

    if (!layoutPrompt(game, battle->order_error.data()))
    {
        return;
    }

    game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    game->focus = game->pressed = 0;
    game->screen = Screen::Disabled;
}

bool returnFromStrike(Game * game)
{
    auto & session = game->session;
    auto & battle = *session.battle;

    if (battle.priorSelection < 0)
    {
        return false;
    }

    air_support::recall(&session);
    session.selected = battle.priorSelection;
    battle.priorSelection = -1;
    battle.repaint = true;
    battle.picked = false;
    const auto & unit = session.units.at(session.selected);

    if (unit.detached)
    {
        battle.no_selection = true;
        return false;
    }

    battle.no_selection = false;
    battle.bank = weapon_bank::selection(unit.uses);
    battle.await_hover = true;
    battle.marker_time = -1;
    battle.marker_dx = battle.marker_dy = battle.marker_dz = 0;
    battle_view::aimSelected(session);
    selectionSound(game, &unit, true);
    followUnit(game, &unit, true);
    refreshSelection(&session);
    return true;
}

void callAirStrike(Game * game)
{
    constexpr int strikeAlreadyUsed = 0x273e;
    constexpr int noAircraft = 0x273f;
    auto & session = game->session;
    auto & battle = *session.battle;
    returnFromStrike(game);

    if (battle.strikeUsed && (game->shared_turn != 0))
    {
        orderError(game, strikeAlreadyUsed);
        return;
    }

    Unit * aircraft = air_support::launchAircraft(game);

    if (aircraft == nullptr)
    {
        orderError(game, noAircraft);
        return;
    }

    battle.priorSelection = session.selected;
    battle.sortie = aircraft;
    battle.strikeUsed = true;
    battle.boarding = false;
    battle.no_selection = false;
    battle.repaint = true;
    battle.picked = false;
    session.selected = session.unitIndex(aircraft);
    battle.bank = weapon_bank::selection(aircraft->uses);
    followUnit(game, aircraft, false);
}

} // namespace

void cycleUnit(Game * game, int previous)
{
    if (returnFromStrike(game))
    {
        return;
    }

    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const int i = eligibleUnit(session, previous, game->shared_turn != 0);

    if ((i < 0) || (i == previous))
    {
        return;
    }

    const Unit * candidate = &session->units.at(i);

    if (previous >= 0)
    {
        clearMarker(game);
    }

    session->selected = i;
    battle->no_selection = false;
    battle->await_hover = true;
    battle->marker_time = -1;
    battle->marker_dx = battle->marker_dy = battle->marker_dz = 0;
    battle->bank = weapon_bank::selection(candidate->uses);
    battle_view::aimSelected(*session);
    selectionSound(game, candidate, true);
    followUnit(game, candidate, true);
}

namespace
{

void centerOnTarget(Session * session, Battle * battle, const Unit * unit)
{
    if (unit->target >= 0)
    {
        flashTarget(session, unit);
        const Position target = session->units.at(unit->target).position;
        centerView(session, target.x, target.y);
        battle->repaint = true;
    }
}

void endBattleTurn(Game * game, const Session * session)
{
    if (session->review != 0)
    {
        reviewResult(game);
    }
    else
    {
        requestEndTurn(game);
    }
}

void toggleBoarding(Session * session, Battle * battle, Unit * unit)
{
    if ((unit->flags & unit_flag::squad) != 0U)
    {
        battle->boarding = !battle->boarding;
        session->pointer = battle->boarding ? tactical_layout::boardingPointer : 0;
    }
    else if ((unit->unitType->flags & unit_type_flag::transport) != 0U)
    {
        if (disembark(session, unit))
        {
            unit->undo.valid = false;
        }

        battle->await_hover = true;
    }
}

void skipUnit(int id, Session * session, Unit * unit)
{
    if (id != tactical_id::next)
    {
        unit->flags |= unit_flag::cargo;
    }

    for (int j = 0; j < session->count; j++)
    {
        session->units.at(j).undo.valid = false;
    }
}

void undoMovement(Game * game, const Unit * unit)
{
    if (unit->undo.valid)
    {
        undoOrder(game);
    }
    else
    {
        orderError(game, 0);
    }
}

bool takeCover(Game * game, Unit * unit)
{
    const Session * session = &game->session;

    if ((squadSize(unit->unitType) != board::squadMembers) || (unit->movement < unit->unitType->speed))
    {
        return false;
    }

    if (!coverAllowed(&session->map, unit->position.x, unit->position.y))
    {
        orderError(game, tactical_layout::transportError);
        return false;
    }

    unit->digging = true;
    /* Setting the leader's action before posing preserves its next frame even as the
       children's actions change. */
    const int retained = unit->pose_frame.at(4) + 1;
    memset(unit->pose_frame.data(), 0, sizeof unit->pose_frame);
    memset(unit->pose_delay.data(), 0, sizeof unit->pose_delay);
    unit->pose_frame.at(4) = retained % unit->art->frames.at(board::heading(unit->position.facing));
    unit->pose_pending = true;
    unit->movement = unit->uses = 0;

    return true;
}

bool blockedDuringReview(int id)
{
    return (id == tactical_id::shoot) || (id == tactical_id::hold) || (id == tactical_id::coverButton) ||
           (id == tactical_id::undo) || (id == tactical_id::transport) || (id == tactical_id::airStrike) ||
           ((id >= tactical_id::north) && (id < tactical_id::north + board::directions));
}

bool changeFieldView(Session & session, Battle & battle, int id)
{
    if (id == tactical_id::panel)
    {
        session.map.fullWidth = !session.map.fullWidth;
        boundView(&session);
        battle.terrain_dirty = true;
        battle.picked = false;
    }
    else if (id == tactical_id::structures)
    {
        battle.markAllStructures = !battle.markAllStructures;
        checkStructures(&session);
    }
    else
    {
        return false;
    }

    battle.repaint = true;
    return true;
}

void issueBattleOrder(Game * game, int id, Session * session, Battle * battle, Unit * unit)
{
    if (id == tactical_id::codexButton)
    {
        codex::openFromMap(*game, battle->no_selection ? nullptr : unit->unitType);
        return;
    }

    if (changeFieldView(*session, *battle, id))
    {
        updateRange(session);
        return;
    }

    if (id == tactical_id::airStrike)
    {
        callAirStrike(game);
    }
    else if (id == tactical_id::optionsButton)
    {
        openSettings(game);
    }
    else if (id == tactical_id::shoot)
    {
        fireSelected(game, "battle_dispatch:2");
    }
    else if (id == tactical_id::aim)
    {
        chooseTarget(session, unit, true);

        centerOnTarget(session, battle, unit);
    }
    else if (id == tactical_id::finish)
    {
        returnFromStrike(game);
        endBattleTurn(game, session);

        if (!session->battle)
        {
            return;
        }
    }
    else if (id == tactical_id::detachment)
    {
        session->moveInFormation = !session->moveInFormation;
    }
    else if ((id == tactical_id::transport) && !battle->no_selection)
    {
        toggleBoarding(session, battle, unit);
    }
    else if (id == tactical_id::rangeButton)
    {
        battle->range = (battle->range + 1) % 3;
    }
    else if ((id == tactical_id::next) || (id == tactical_id::coverButton) || (id == tactical_id::hold))
    {
        if ((id == tactical_id::coverButton) && !takeCover(game, unit))
        {
            return;
        }

        skipUnit(id, session, unit);

        cycleUnit(game, session->selected);
    }
    else if (id == tactical_id::undo)
    {
        undoMovement(game, unit);
    }
    else if ((id >= tactical_id::north) && (id < tactical_id::north + board::directions))
    {
        unit->position.facing = board::standing(id - tactical_id::north);
        scatterSquadMembers(unit, &game->rng);
    }
    else if (id != 0)
    {
        strcpy(game->notice.data(), "This command is not ported yet.");
    }

    updateRange(session);
}

void command(Game * game, int id)
{
    if ((id != tactical_id::optionsButton) && (id != tactical_id::shoot))
    {
        clickSound(game);
    }

    Session * session = &game->session;
    Battle * battle = session->battle.get();
    Unit * unit = &session->units.at(session->selected);

    if ((id == tactical_id::zoomIn) || (id == tactical_id::zoomOut))
    {
        if (session->zoom == (id == tactical_id::zoomIn ? board::fullZoom : 4))
        {
            return;
        }

        zoomView(session, id == tactical_id::zoomIn);
        battle->repaint = true;
        battle->zoom_changed = true;
    }
    else if (id == tactical_id::center)
    {
        centerView(session, unit->position.x, unit->position.y);
    }
    else if ((id > tactical_id::speedButton) && (id <= tactical_id::speedButton + tactical_layout::speedLevels))
    {
        battle->speed = battle->speed_button = id - tactical_id::speedButton;
    }

    else if ((battle->pending == 0) || ((session->review != 0) && (id == tactical_id::finish)))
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

        if (layoutPrompt(game, session->leave.data()))
        {
            game->screen = Screen::Leave;
        }

        return true;
    }

    if ((session->turn != session->owner) || ((battle->pending == field_action::handover) && (session->review == 0)))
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

bool handleBattlePointer(Game * game, Input input, Session * session, Battle * battle, int previous, int x, int y)
{
    battle->shifted = (input.type != EventType::Up) && (binary::masked(input.key, pointer_button::pointerShift) != 0);

    if (!session->map.fullWidth && (x >= viewport::mapLeft) && (x < viewport::mapRight) && (y >= viewport::mapTop) &&
        (y < viewport::mapBottom))
    {
        if ((previous != 0) && (battle->key_hover == 0))
        {
            battle->key_hover = previous;
        }

        if (input.type == EventType::Down)
        {
            battle->picked = false;
            const int row = (y - 10) / 2;
            centerView(session, ((x - viewport::mapLeft) / 2) + 1 - binary::parity(row), row);
            boundView(session);
            battle->repaint = true;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return true;
    }

    if ((battle->pending == 0) && fieldHover(game))
    {
        if (previous != 0)
        {
            battle->key_hover = previous;
        }

        if ((input.type == EventType::Down) && layoutPrompt(game, battle->field_question.data()))
        {
            game->pressed = game->focus = 0;
            game->screen = Screen::ShutdownField;
        }

        return true;
    }

    if ((battle->pending == 0) && panelHover(game))
    {
        if (previous != 0)
        {
            battle->key_hover = previous;
        }

        if (input.type == EventType::Down)
        {
            panelRow(session, x, y - tactical_layout::panelY, true);
        }

        hint(game);
        session->show_hint = true;
        game->pressed = 0;
        return true;
    }

    return false;
}

bool handlePendingPointer(Game * game, Input input, Session * session, Battle * battle, int x, int y)
{
    if ((battle->pending != 0) && (x < session->map.viewWidth()) && (y < viewport::height))
    {
        if (input.type != EventType::Up)
        {
            session->pointer = tactical_layout::blockedPointer;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return true;
    }

    /* A blocked Shift order keeps its range diagnostic until the
       next hover, even after the button and modifier are released. */
    const bool blocked = (input.type == EventType::Up) && (binary::masked(input.key, pointer_button::pointerShift) != 0) &&
                         (session->pointer == 6) && (battle->pending == 0) && (session->units.at(session->selected).uses != 0);

    if (blocked)
    {
        // A real move supersedes this diagnostic. Unlike a shot, a
        // rejected order needs no second pick after the next repaint.
        battle->rejectedOrderHint = true;
    }

    if (!blocked && (!battle->boarding || (input.type != EventType::Down)) &&
        ((input.type != EventType::Up) ||
         (((session->units.at(session->selected).flags & unit_flag::aircraft) == 0U) && !battle->board_clicked)))
    {
        hint(game);
    }

    if (input.type == EventType::Up)
    {
        battle->board_clicked = false;
    }

    return false;
}

void selectFriendlyUnit(Game * game, Session * session, Battle * battle, int unitIndex)
{
    if ((unitIndex >= 0) && (session->units.at(unitIndex).side == session->owner))
    {
        const int error = embark(session, &session->units.at(session->selected), &session->units.at(unitIndex));

        if (error != 0)
        {
            orderError(game, error);
        }
        else
        {
            command(game, tactical_id::next);
            battle->board_clicked = true;
            battle->hide_hint = false;
            battle->await_hover = false;
            game->notice.front() = 0;
        }
    }
}

void handlePickedUnit(Game * game, Session * session, Battle * battle, const SpritePixel * picked, int unitIndex)
{
    if ((unitIndex == session->selected) && (session->review == 0) &&
        ((session->units.at(unitIndex).flags & unit_flag::aircraft) != 0U))
    {
        adjustFlight(session,
                     &session->units.at(unitIndex),
                     picked->shadow ? -tactical_layout::heightStep : tactical_layout::heightStep);
    }
    else if ((session->units.at(unitIndex).side != session->owner) && (session->review == 0) && (session->pointer == 3))
    {
        chargeTarget(game, &session->units.at(session->selected), &session->units.at(unitIndex));
        session->pointer = battle->shifted ? tactical_layout::shiftPointer : 0;
    }
    else if ((session->units.at(unitIndex).side != session->owner) && (session->review == 0) &&
             (session->pointer == tactical_layout::firePointer))
    {
        session->units.at(session->selected).target = unitIndex;
        fireSelected(game, "battle_input:1");
        session->pointer = 0;
    }
    else if ((session->units.at(unitIndex).side == session->owner) &&
             ((game->shared_turn == 0) || (session->action_mode != 1) ||
              (session->units.at(unitIndex).detachment == session->units.at(session->selected).detachment)) &&
             ((session->armies.at(session->owner).detachmentFlags.at(session->units.at(unitIndex).detachment) &
               tactical_layout::visible) == 0U))
    {
        if (returnFromStrike(game))
        {
            return;
        }

        if (session->selected != unitIndex)
        {
            clearMarker(game);
            battle->marker_time = -1;
        }

        session->selected = unitIndex;
        battle->marker_dx = battle->marker_dy = battle->marker_dz = 0;
        battle->bank = weapon_bank::selection(session->units.at(unitIndex).uses);
        battle_view::aimSelected(*session);
        selectionSound(game, &session->units.at(unitIndex), true);
        refreshSelection(session);
    }
}

void targetBattleCell(Game * game, Session * session, const Battle * battle, int x, int y, int & col, int & row)
{
    if ((session->pointer == tactical_layout::firePointer) && battleCell(session, x, y, &col, &row))
    {
        fireCell(game, Position{.x = col, .y = row, .facing = 0});
    }

    session->pointer = battle->shifted ? tactical_layout::shiftPointer : 0;
}

void pressBattleControl(Game * game, Session * session, const Battle * battle, int id)
{
    if (battle->pending != 0)
    {
        session->pointer = 0;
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

void selectWeaponBank(Input input, Session * session, Battle * battle)
{
    if (battle->pending != 0)
    {
        return;
    }

    Unit * unit = &session->units.at(session->selected);
    const UnitType * unitType = unit->unitType;
    const std::array<int, 4> slots = {{1, unitType->split, unitType->mount.front(), unitType->mount.at(1)}};
    const int bank = input.key - '1';

    if (slots.at(bank) == 0)
    {
        return;
    }

    if ((bank == 2) && (battle->bank == bank) && (unitType->mount.at(1) > unitType->mount.front() + 1))
    {
        unit->flags ^= tactical_layout::alternateBank;
    }

    battle->bank = bank;

    if (battle->range == 2)
    {
        updateRange(session);
    }
}

void changeAltitude(Input input, Session * session, const Battle * battle)
{
    if ((battle->pending == 0) && (session->review == 0) && !battle->no_selection)
    {
        adjustFlight(session,
                     &session->units.at(session->selected),
                     (input.key == ',') || (input.key == '<') ? -tactical_layout::heightStep : tactical_layout::heightStep);
    }
}

void showBattlePicker(Game * game, Input input, Battle * battle)
{
    if (battle->pending == 0)
    {
        if (battle->key_hover == 0)
        {
            battle->key_hover = commandAt(game);
        }

        openPicker(game, input.key == 's');
    }
}

void handleBattleKey(Game * game, Input input, Session * session, Battle * battle)
{
    switch (input.key)
    {
        case 'a':
            command(game, tactical_id::airStrike);
            break;

        case 'h':
            command(game, tactical_id::codexButton);
            break;

        case 'p':
            command(game, tactical_id::structures);
            break;

        case 'o':
        case key_code::escape:
            /* The modal dialog owns mouse motion until the map receives
               another hover. Preserve the previously highlighted button. */
            if (battle->key_hover == 0)
            {
                battle->key_hover = commandAt(game);
            }

            command(game, tactical_id::optionsButton);
            break;

        case 'v':
            command(game, tactical_id::panel);
            break;

        case 'q':
            /* The modal prompt takes the next idle poll. A queued map
               hover must not be delivered on return from the AI turn. */
            battle->await_hover = false;
            battle->key_hover = tactical_id::finish;
            battle->rejectedOrderHint = false;
            command(game, tactical_id::finish);
            break;

        case 'n':
            battle->key_hover = tactical_id::next;
            command(game, tactical_id::next);
            break;

        case 't':
            battle->key_hover = tactical_id::aim;
            command(game, tactical_id::aim);
            break;

        case 'b':
            battle->key_hover = tactical_id::transport;
            command(game, tactical_id::transport);
            break;

        case key_code::keyFire:
            command(game, tactical_id::shoot);
            break;

        case ',':
        case '<':
        case '.':
        case '>':
            changeAltitude(input, session, battle);

            break;

        case 's':
        case 'l':
            showBattlePicker(game, input, battle);

            break;

        case ' ':
            command(game, tactical_id::hold);
            break;

        case 'g':
            game->options.grid = static_cast<int>(game->options.grid == 0);
            battle->projected_spans = false;
            break;

        case 'i':
            battle->key_hover = tactical_id::detachment;
            command(game, tactical_id::detachment);
            break;

        case 'u':
            command(game, tactical_id::undo);
            break;

        case 'c':
            command(game, tactical_id::center);
            break;

        case 'e':
            command(game, tactical_id::coverButton);
            break;

        case 'x':
            battle->key_hover = tactical_id::zoomOut;
            command(game, tactical_id::zoomOut);
            break;

        case 'z':
            battle->key_hover = tactical_id::zoomIn;
            command(game, tactical_id::zoomIn);
            break;

        case 'm':
        case 'f':
        {
            if (battle->pending != 0)
            {
                break;
            }

            const int mode = input.key == 'm' ? 1 : 2;
            battle->range = battle->range == mode ? 0 : mode;
            updateRange(session);
            break;
        }

        case '-':
            if (battle->speed > 1)
            {
                command(game, tactical_id::speedButton + battle->speed - 1);
            }

            break;

        case '+':
        case '=':
            if (battle->speed < tactical_layout::speedLevels)
            {
                command(game, tactical_id::speedButton + battle->speed + 1);
            }

            break;

        case '1':
        case '2':
        case '3':
        case '4':
        {
            selectWeaponBank(input, session, battle);

            break;
        }

        default:
            break;
    }
}

bool processBattlePointer(Game * game, Input input, Session * session, Battle * battle)
{
    const int previous = commandAt(game);
    const int x = game->x = input.x;
    const int y = game->y = input.y;

    if (handleBattlePointer(game, input, session, battle, previous, x, y))
    {
        return false;
    }

    battle->key_hover = 0;
    const int id = commandAt(game);

    if (handlePendingPointer(game, input, session, battle, x, y))
    {
        return false;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = id;
        int col{};
        int row{};

        if ((battle->pending == 0) && (x >= 0) && (x < session->map.viewWidth()) &&
            (static_cast<unsigned>(y) < viewport::height))
        {
            const SpritePixel * picked = pickUnit(session, x, y);
            const int unitIndex = (picked != nullptr) ? picked->owner - 1 : -1;

            if (battle->boarding)
            {
                battle->boarding = false;
                session->pointer = 0;

                selectFriendlyUnit(game, session, battle, unitIndex);

                return false;
            }

            if (unitIndex >= 0)
            {
                handlePickedUnit(game, session, battle, picked, unitIndex);
            }
            else if ((session->pointer == tactical_layout::firePointer) || (session->pointer == tactical_layout::shiftPointer))
            {
                targetBattleCell(game, session, battle, x, y, col, row);
            }
            else if ((session->review != 0) || !battleCell(session, x, y, &col, &row) || !issueOrder(game, col, row))
            {
                session->pointer = tactical_layout::blockedPointer;
            }

            /* Restore the modifier cursor after any tile order, including movement with a spent
               launcher. */
            else
            {
                session->pointer = battle->shifted ? tactical_layout::shiftPointer : 0;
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
        if (!processBattlePointer(game, input, session, battle))
        {
            return;
        }
    }

    if (session->battle)
    {
        boundView(session);
    }
}
