#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "ui/quick_battle.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace codex_layout
{

constexpr int infantry = 0x10;
constexpr int weaponSlots = 0x30;
constexpr int lightVehicle = 0x20;
constexpr int vehicle = 0x50;
constexpr int heavy = 0x60;
constexpr int engine = 0x80;
constexpr int walker = 0x40;
constexpr int titan = 0x70;
constexpr int flyer = 0x90;
constexpr int imperialException = 1206;
constexpr int orkException = 3224;
constexpr int armyTypeStride = 1000;
constexpr int keyModulus = 10000;
constexpr int fieldBytes = 32;
constexpr int rowHeight = 30;
constexpr int scrollMs = 50;
constexpr int articleX = 28;
constexpr int articleY = 25;
constexpr int lineHeight = 12;
constexpr int iconSide = 20;
constexpr int activeRow = 0x1800;
constexpr int rowEdge = 29;
constexpr int iconTop = 5;
constexpr int textTop = 7;
constexpr int twoDigits = 10;
constexpr int twoDigitInset = 16;
constexpr int singleDigitInset = 8;
constexpr int detailWidth = 198;
constexpr int detailHeight = 135;
constexpr int firstLine = 19;
constexpr int rightEdge = 197;
constexpr int secondLine = 30;
constexpr int shortHeading = 46;
constexpr int thirdLine = 41;
constexpr int longHeading = 57;
constexpr int middleColumn = 80;
constexpr int ruleWidth = 195;
constexpr int ruleColour = 16;
constexpr int columnCount = 5;
constexpr int labelHeight = 11;
constexpr int photoWidth = 448;
constexpr int photoHeight = 280;
constexpr int photoX = 18;
constexpr int photoY = 15;
constexpr Rect previewBounds{.x = 501, .y = 64, .w = art::previewWidth, .h = art::previewHeight};
constexpr int detailTop = 332;
constexpr int scrollDelayMs = 10;
constexpr int hintX = 16;
constexpr int hintY = 309;
constexpr int hintWidth = 382;
constexpr int buttonType = 7;

} // namespace codex_layout

namespace codex_id
{

constexpr int listControl = 100;
constexpr int photo = 227;
constexpr int lore = 3000;
constexpr int imperial = lore + 1;
constexpr int ork = imperial + 1;
constexpr int eldar = ork + 1;
constexpr int credits = eldar + 1;
constexpr int tyranid = credits + 1;
constexpr int chaos = tyranid + 1;
constexpr int infantry = 3300;
constexpr int other = 3303;
constexpr int accent = quick_battle_ui::light;
constexpr int white = 0x7fff;

} // namespace codex_id

namespace
{

int category(const UnitType * unitType)
{
    switch (unitType->flags & unit_type_flag::classMask)
    {
        case codex_layout::infantry:
        case codex_layout::weaponSlots:
            return 0;

        case codex_layout::lightVehicle:
        case codex_layout::vehicle:
        case codex_layout::heavy:
        case codex_layout::engine:
            return 1;

        case codex_layout::walker:
        case codex_layout::titan:
            return 2;

        case codex_layout::flyer:
            return 3;

        default:
            return -1;
    }
}

void directory(Game * game)
{
    Setup * setup = &game->setup;
    setup->first = setup->index = setup->total = 0;

    for (size_t i = 0; i < game->catalogue.unitTypeCount; i++)
    {
        const UnitType * unitType = &storage::at(std::span{game->catalogue.unitTypes, game->catalogue.unitTypeCount}, i);

        if ((unitType->key == codex_layout::imperialException) || (unitType->key == codex_layout::orkException))
        {
            continue;
        }

        if ((static_cast<int>(unitType->key / codex_layout::armyTypeStride == 3) == setup->codexArmyType) &&
            (category(unitType) == setup->category))
        {
            setup->rows.at(setup->total++) = unitType;
        }
    }
}

void selectPage(Game * game, const char * name)
{
    Setup * setup = &game->setup;
    const UnitType * u = (setup->total != 0) ? setup->rows.at(setup->index) : nullptr;
    std::array<char, game_limits::labelBytes> path{};
    std::array<char, codex_layout::fieldBytes> key{};

    if (u != nullptr)
    {
        text::write(key, "unit%d", u->key % codex_layout::keyModulus);
        name = key.data();
    }

    setup->photo = {};

    if (name != nullptr)
    {
        text::write(path, "pedia/%s.tga", name);

        // Some entries have their own article but share the unit type's portrait.
        if ((u != nullptr) && !probeAsset(game->root, path.data()))
        {
            text::write(path, "pedia/unit%d.tga", u->auxiliarySpriteKey % codex_layout::keyModulus);
        }

        imageLoad(game->root, path.data(), &setup->photo, true);
        text::write(path, "pedia/%s.txt", name);
        Asset article;

        if (readAsset(game->root, path.data(), &article))
        {
            setup->article = {};
            setup->article = std::move(article);
        }
    }

    setup->started = game->now;
    setup->skip_text = false;
    freePages(&game->session);
    art::loadPreview(game, setup->preview, u);
}

} // namespace

bool openCodex(Game * game)
{
    Setup * setup = &game->setup;
    setup->rows.allocate(game->catalogue.unitTypeCount);
    setup->plane.allocate(art::previewArea);

    if (!setup->rows || !setup->plane || !readAsset(game->root, "char77.fnt", &setup->small_font) ||
        (setup->small_font.size < 4) || !readAsset(game->root, "set.muk", &setup->sets))
    {
        return false;
    }

    const UnitType * initial = game->quickBattleSetup ? game->quickBattleSetup->companyScreen.codex_unit : setup->codexUnit;

    if ((initial != nullptr) && (category(initial) >= 0))
    {
        setup->category = category(initial);
        setup->codexArmyType = static_cast<int>(initial->key / codex_layout::armyTypeStride == 3);
    }

    directory(game);

    for (int i = 0; i < setup->total; i++)
    {
        if (setup->rows.at(i) == initial)
        {
            setup->index = i;

            if (i >= 4)
            {
                setup->first = i < setup->total - 4 ? i : setup->total - 4;
            }

            setup->focus = codex_id::listControl;
            break;
        }
    }

    selectPage(game, nullptr);
    return (setup->total != 0) && (setup->photo.pixels != nullptr) && (setup->article.bytes != nullptr) &&
           (setup->preview.poses.front().front().count != 0);
}

void selectCodexIndex(Game & game, int index)
{
    auto * setup = &game.setup;

    if ((index < 0) || (index >= setup->total) || (index == setup->index))
    {
        return;
    }

    setup->first = std::min(index, setup->first);

    if (index >= setup->first + 4)
    {
        setup->first = index - 3;
    }

    setup->index = index;
    selectPage(&game, nullptr);
}

void codexSelect(Game * game, int id)
{
    Setup * setup = &game->setup;
    const char * name = nullptr;

    switch (id)
    {
        case 'p':
            id = codex_id::imperial;
            break;

        case 'o':
            id = codex_id::ork;
            break;

        case 'i':
            id = codex_id::infantry;
            break;

        case 'v':
            id = codex_id::infantry + 1;
            break;

        case 's':
            id = codex_id::infantry + 2;
            break;

        default:
            break;
    }

    if (id == codex_id::photo)
    {
        setup->skip_text = true;
        return;
    }

    if (id == codex_id::credits)
    {
        if (game->session.viewer == game->session.currentPlayer)
        {
            playCinematic(game, "video/Scene18.smk");
            startTrack(game, game->session.battle ? game->playlist.at(game->track_index) : 1);
        }

        return;
    }

    if ((id == codex_id::imperial) || (id == codex_id::ork) || ((id >= codex_id::infantry) && (id <= codex_id::other)))
    {
        if (id >= codex_id::infantry)
        {
            setup->category = id - codex_id::infantry;
        }
        else
        {
            setup->codexArmyType = id - codex_id::imperial;
        }

        directory(game);
    }
    else if ((id == codex_id::listControl) || (id == key_code::keyUp) || (id == key_code::keyDown))
    {
        const int row = (game->y - setup->controls.front().rect.y) / codex_layout::rowHeight;
        const int next = setup->index + (id == key_code::keyDown ? 1 : -1);
        selectCodexIndex(*game, id == codex_id::listControl ? setup->first + row : next);
        return;
    }
    else if ((id == codex_id::lore) || (id == codex_id::eldar) || (id == codex_id::tyranid) || (id == codex_id::chaos))
    {
        setup->total = setup->first = setup->index = 0;

        switch (id)
        {
            case codex_id::lore:
                name = "backgrnd";
                break;

            case codex_id::eldar:
                name = "eldar";
                break;

            case codex_id::tyranid:
                name = "tyran";
                break;

            default:
                name = "chaos";
                break;
        }
    }
    else
    {
        return;
    }

    selectPage(game, name);
}

/* Each 50 ms tick draws a quarter-strength letter, then the two trailing
   cursors retrace it at half and full intensity. CRLF is one input byte. */
namespace
{

void article(Game * game)
{
    const Setup * setup = &game->setup;
    unsigned remaining = setup->skip_text ? UINT32_MAX : (game->now - setup->started) / codex_layout::scrollMs;
    int x = codex_layout::articleX;
    int y = codex_layout::articleY;
    bool highlight = false;

    for (size_t i = 0; (i < setup->article.size) && (remaining != 0U) && (y < canvas::height); i++)
    {
        const unsigned char ch = storage::at(setup->article.contents(), i);

        if (ch == '\r')
        {
            continue;
        }

        if (ch == '~')
        {
            highlight = true;
            continue;
        }

        if (ch == ' ')
        {
            highlight = false;
        }

        if (ch == '\n')
        {
            x = codex_layout::articleX;
            y += codex_layout::lineHeight;
        }
        else if (x < canvas::width)
        {
            x += briefLetter(&game->surface,
                             setup->small_font.asFile(),
                             ch,
                             x,
                             y,
                             highlight ? codex_id::accent : codex_id::white,
                             remaining > 2 ? 0 : 3 - static_cast<int>(remaining));
        }

        remaining--;
    }
}

void drawRows(Game * game)
{
    Setup * setup = &game->setup;
    Surface * surface = &game->surface;
    const Rect rect = setup->controls.front().rect;
    const bool focus = setup->focus == codex_id::listControl;
    bevel(surface, rect, 1, focus);
    fill(surface, rect, palette::paper);
    Image icon = game->unit_icons.asImage();
    icon.frames = icon.height / codex_layout::iconSide;
    icon.height = codex_layout::iconSide;

    for (int i = setup->first; (i < setup->total) && (i < setup->first + 4); i++)
    {
        const UnitType * unitType = setup->rows.at(i);
        const int y = rect.y + ((i - setup->first) * 30);
        const int w = rect.w - 18;
        fill(surface,
             Rect{.x = rect.x, .y = y, .w = w, .h = codex_layout::rowHeight},
             game->quickBattleSetup ? codex_layout::activeRow : 0);
        fill(surface, Rect{.x = rect.x, .y = y, .w = w, .h = 1}, palette::highlight);
        fill(surface, Rect{.x = rect.x, .y = y + codex_layout::rowEdge, .w = w, .h = 1}, palette::dim);
        blit(surface, &icon, art::iconIndex(unitType->icon), rect.x + 2, y + codex_layout::iconTop, true);
        const int x = rect.x + 25 + ((w - 25) / 2) - (textWidth(setup->small_font.asFile(), unitType->name.data()) / 2);
        paintText(surface,
                  setup->small_font.asFile(),
                  unitType->name.data(),
                  x,
                  y + codex_layout::textTop,
                  i == setup->index ? codex_id::accent : codex_id::white);
    }

    const Rect bar = scroll_bar::listBar(rect);
    bevel(surface, bar, 1, focus);
    scroll_bar::draw(*game, setup->scroll, bar, setup->index, setup->total, focus);
}

void caption(Game * game, int x, int y, const char * text, int ink)
{
    const File font = game->setup.small_font.asFile();

    if (x < 0)
    {
        x = -x - textWidth(font, text);
    }

    paintText(&game->surface, font, text, x, y, ink);
}

/* Armour row thresholds are cumulative endpoints, not weights. */
void armourCaption(const UnitType * unitType, std::array<char, game_limits::labelBytes> & text)
{
    int total = 0;
    std::array<int, 3> rating = {};

    for (int i = 0; i < 4; i++)
    {
        const int end = binary::signExtend(unitType->armour.at(i).at(1));

        if (end <= 0)
        {
            continue;
        }

        for (int j = 0; j < 3; j++)
        {
            rating.at(j) += (end - total) * static_cast<int8_t>(unitType->armour.at(i).at(2 + j));
        }

        total = end;
    }

    if (total != 0)
    {
        for (int i = 0; i < 3; i++)
        {
            rating.at(i) /= total;
        }
    }

    if (rating.front() < 0)
    {
        text.front() = '-';
        text.at(1) = '\0';
    }
    else
    {
        text::write(text, "Armor: %d/%d/%d", rating.front(), rating.at(1), rating.at(2));
    }
}

} // namespace

void weaponStats(Game * game, const Weapon * weapon, int quantity, int baseHitChance, int x, int y)
{
    if (quantity == 0)
    {
        quantity = 1;
    }

    std::array<char, codex_layout::fieldBytes> text{};
    text::write(text, "%d", quantity);
    caption(game, x, y, text.data(), codex_id::white);
    caption(game,
            x + (quantity >= codex_layout::twoDigits ? codex_layout::twoDigitInset : codex_layout::singleDigitInset),
            y,
            (weapon != nullptr) ? weapon->name.data() : "Selected Weapon",
            codex_id::white);
    const std::array<int, 4> values = {
        {
            (weapon != nullptr) && (weapon->range != 255) ? weapon->range : 0,
            (weapon != nullptr) ? weapon->rateOfFire : 0,
            (weapon != nullptr) && (weapon->penetration > 0) ? weapon->penetration : 0,
            baseHitChance,
        },
    };
    const std::array<int, 4> offsets = {{122, 140, 170, 195}};

    for (int j = 0; j < 4; j++)
    {
        if ((j == 3) && ((weapon == nullptr) || (weapon->range != 0U)))
        {
            text::write(text, "%d%%", values.at(j));
        }
        else if ((j != 3) && (values.at(j) != 0))
        {
            text::write(text, "%d", values.at(j));
        }
        else
        {
            strcpy(text.data(), "-");
        }

        caption(game, -x - offsets.at(j), y, text.data(), codex_id::white);
    }
}

namespace
{

void templateStats(Game * game, const UnitType * unitType, int x, int y)
{
    std::array<char, game_limits::labelBytes> text{};
    fill(&game->surface, Rect{.x = x, .y = y, .w = codex_layout::detailWidth, .h = codex_layout::detailHeight}, 0);

    if (unitType == nullptr)
    {
        return;
    }

    paintText(&game->surface, game->font.asFile(), unitType->name.data(), x + 3, y + 3, codex_id::white);
    text::write(text, "Move: %d", 2 * unitType->halfMovementRate);
    caption(game, x + 3, y + codex_layout::firstLine, text.data(), codex_id::accent);
    armourCaption(unitType, text);
    caption(game, -x - codex_layout::rightEdge, y + codex_layout::firstLine, text.data(), codex_id::accent);
    text::write(text, "Close Assault: %d", unitType->closeAssaultFactor);
    caption(game, x + 3, y + codex_layout::secondLine, text.data(), codex_id::accent);
    text::write(text, "Cost: %d", unitType->cost);
    caption(game, -x - codex_layout::rightEdge, y + codex_layout::secondLine, text.data(), codex_id::accent);
    int heading = y + codex_layout::shortHeading;

    if (unitType->transportCapacity != 0U)
    {
        text::write(text, "Transports %d", static_cast<int8_t>(unitType->transportCapacity));
        caption(game, x + 3, y + codex_layout::thirdLine, text.data(), codex_id::accent);
        heading = y + codex_layout::longHeading;
    }

    if ((unitType->shields != 0U) || (static_cast<int8_t>(unitType->hits) > 1))
    {
        if (unitType->shields != 0U)
        {
            const int shields = binary::signExtend(unitType->shields);
            const char * kind = "Power Fields";

            if (unitType->shieldType == shield_type::voidShield)
            {
                kind = "Void Shields";
            }
            else if (unitType->shieldType == shield_type::kustomForceField)
            {
                kind = "Kustom Field";
            }

            text::write(text, "%d %s", abs(shields), kind);
            caption(game, x + codex_layout::middleColumn, y + codex_layout::thirdLine, text.data(), codex_id::accent);
        }

        text::write(text, "%d Hits", static_cast<int8_t>(unitType->hits));
        caption(game, -x - codex_layout::rightEdge, y + codex_layout::thirdLine, text.data(), codex_id::accent);
        heading = y + codex_layout::longHeading;
    }

    fill(&game->surface, Rect{.x = x + 2, .y = heading - 4, .w = codex_layout::ruleWidth, .h = 1}, codex_layout::ruleColour);
    const std::array<int, 5> keys = {{1040, 1050, 1045, 1060, 1070}};
    const std::array<int, 5> offsets = {{3, 108, 138, 152, 181}};

    for (int i = 0; i < codex_layout::columnCount; i++)
    {
        if (message(game->setup.strings, keys.at(i), text.data(), sizeof text))
        {
            caption(game, x + offsets.at(i), heading, text.data(), codex_id::accent);
        }
    }

    int line = heading + codex_layout::labelHeight;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (unitType->weapons.at(i) == -2)
        {
            continue;
        }

        weaponStats(game, unitType->weapon.at(i), unitType->weaponsInSlot.at(i), unitType->baseHitChance.at(i), x + 3, line);
        line += art::fontHeight(game->setup.small_font) + 2;
    }
}

} // namespace

void drawCodex(Game * game)
{
    Setup * setup = &game->setup;
    const UnitType * unitType = (setup->total != 0) ? setup->rows.at(setup->index) : nullptr;

    if ((setup->photo.width == codex_layout::photoWidth) && (setup->photo.height == codex_layout::photoHeight))
    {
        blit(&game->surface, &setup->photo, 0, codex_layout::photoX, codex_layout::photoY, false);
    }

    article(game);
    templateStats(game, unitType, codex_layout::photoX, codex_layout::detailTop);
    drawRows(game);

    /* The first preview is published by the 10 ms animation timer. */
    if ((unitType != nullptr) && (game->now - setup->started >= codex_layout::scrollDelayMs))
    {
        art::drawPreview(game, setup->preview, codex_layout::previewBounds, art::previewWidth / 2, 0, game->now);
    }

    if (game->quickBattleSetup)
    {
        fill(&game->surface,
             Rect{
                 .x = codex_layout::hintX,
                 .y = codex_layout::hintY,
                 .w = codex_layout::hintWidth,
                 .h = art::fontHeight(game->font),
             },
             quick_battle_ui::paper);
        paintText(&game->surface,
                  game->font.asFile(),
                  setup->hint.data(),
                  codex_layout::hintX,
                  codex_layout::hintY,
                  codex_id::accent);
    }

    for (int i = 0; i < setup->count; i++)
    {
        const OptionControl * c = &setup->controls.at(i);

        if (c->type != codex_layout::buttonType)
        {
            continue;
        }

        const int frame = game->pressed == c->id ? 2 : static_cast<int>(setup->focus == c->id);
        blit(&game->surface, &c->art, frame, c->rect.x, c->rect.y, true);
    }
}
