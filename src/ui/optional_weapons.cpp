#include "fl/battle/army.hpp"
#include "fl/battle/weapon_slots.hpp"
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
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace optional_weapons_layout
{

constexpr int pathBytes = 48;
constexpr int maxCharacters = 79;
constexpr int textWidth = 172;
constexpr int weaponSlotWidth = 200;
constexpr int weaponSlotHeight = 20;
constexpr int rowPitch = 13;
constexpr int textInset = 5;
constexpr int scrollInsetWithBorder = 18;
constexpr int firstLabel = 102;
constexpr int labelLeft = 426;
constexpr int labelTop = 225;
constexpr int labelPitch = 17;
constexpr int valueLeft = 484;
constexpr int secondLine = 242;
constexpr int lineLeft = 425;
constexpr int lineTop = 260;
constexpr int lineWidth = 197;
constexpr int lineColour = 16;
constexpr int columnCount = 5;
constexpr int columnTop = 262;
constexpr int weaponSlotTop = 273;
constexpr int centre = 320;
constexpr int titleTop = 68;
constexpr int suffixTop = 387;
constexpr int captionTop = 374;
constexpr int listType = 6;
constexpr int weaponSlotCentre = 100;
constexpr int visibleRows = 10;
constexpr int pageSplit = 150;

} // namespace optional_weapons_layout

namespace optional_weapons_id
{

constexpr int previous = 100;
constexpr int next = previous + 1;
constexpr int info = 200;
constexpr int optionsButton = 210;
constexpr int weaponSlotButton = 600;
constexpr int white = 0x7fff;

} // namespace optional_weapons_id

void freeOptionalWeapons(OptionalWeapons * optionalWeapons)
{
    *optionalWeapons = OptionalWeapons{};
}

namespace
{

bool optionOrder(const Weapon * weapon, const Weapon * b)
{
    return compareText(weapon->name.data(), b->name.data()) < 0;
}

/* Selection changes the preview only. A missing description retains the lines of the
   previous weapon. */
void preview(Game * game, int index)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;

    if ((index < 0) || (index >= optionalWeapons->choices))
    {
        return;
    }

    optionalWeapons->index = index;
    const int visibleRows = optionalWeapons->controls.at(2).rect.h / 13;

    optionalWeapons->top = std::min(index, optionalWeapons->top);

    if (index >= optionalWeapons->top + visibleRows)
    {
        optionalWeapons->top = index + 1 - visibleRows;
    }

    std::array<char, optional_weapons_layout::pathBytes> path{};
    text::write(path, "pedia/weap%d.txt", optionalWeapons->options.at(index)->key);
    Asset file;

    if (!readAsset(game->root, path.data(), &file))
    {
        return;
    }

    optionalWeapons->first = optionalWeapons->rows = 0;
    size_t start = 0;

    while ((start < file.size) && std::cmp_less(optionalWeapons->rows, quick_battle_ui::optionalWeaponsLines))
    {
        auto & line = optionalWeapons->lines.at(optionalWeapons->rows++);
        int n = 0;
        int space = 0;

        while ((start < file.size) && (n < optional_weapons_layout::maxCharacters))
        {
            const char ch = static_cast<char>(storage::at(file.contents(), start++));

            if (ch == '\r')
            {
                continue;
            }

            if (ch == '\n')
            {
                break;
            }

            line.at(n++) = ch;
            line.at(n) = 0;

            if (ch == ' ')
            {
                space = n;
            }

            if ((textWidth(game->font.asFile(), line.data()) > optional_weapons_layout::textWidth) && (space != 0))
            {
                start -= n - space;
                n = space;
                break;
            }
        }

        line.at(n) = 0;
    }

    file = {};
}

bool selectWeaponSlot(Game * game, int weaponSlotIndex)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;
    const UnitOptionalWeapons * item = &optionalWeapons->items.at(optionalWeapons->current);
    const WeaponSlot * weaponSlot = weaponSlotOptions(item->unitType->key, weaponSlotIndex);

    if (weaponSlot == nullptr)
    {
        return false;
    }

    optionalWeapons->weaponSlotIndex = weaponSlotIndex;
    optionalWeapons->choices = optionalWeapons->top = 0;

    for (const auto & option : weaponSlot->options)
    {
        if (option.key == 0)
        {
            break;
        }

        const Weapon * weapon = findWeapon(&game->catalogue, option.key);

        if ((weapon == nullptr) || std::cmp_greater_equal(optionalWeapons->choices, quick_battle_ui::weaponSlotOptions))
        {
            return false;
        }

        if ((weaponSlot->classes & weapon->flags) == 0U)
        {
            continue;
        }

        optionalWeapons->options.at(optionalWeapons->choices++) = weapon;
    }

    std::ranges::stable_sort(std::span{optionalWeapons->options}.first(optionalWeapons->choices), optionOrder);

    for (int i = 0; i < optionalWeapons->choices; i++)
    {
        if (optionalWeapons->options.at(i) != item->weapons.at(weaponSlotIndex))
        {
            continue;
        }

        preview(game, i);
        return true;
    }

    return false;
}

bool visible(const OptionalWeapons * optionalWeapons, int id)
{
    if (id == optional_weapons_id::previous)
    {
        return optionalWeapons->current > 0;
    }

    if (id == optional_weapons_id::next)
    {
        return optionalWeapons->current + 1 < optionalWeapons->count;
    }

    if (id == quick_battle_ui::done)
    {
        return optionalWeapons->current + 1 == optionalWeapons->count;
    }

    return true;
}

bool contains(Rect rect, int x, int y)
{
    return (x >= rect.x) && (x < rect.x + rect.w) && (y >= rect.y) && (y < rect.y + rect.h);
}

struct OptionalWeaponsHit
{
    int id{};
    Rect rect{};
};

OptionalWeaponsHit hit(const OptionalWeapons * optionalWeapons, int x, int y)
{
    for (int i = 0; i < optionalWeapons->weaponSlotCount; i++)
    {
        if (contains(optionalWeapons->weaponSlots.at(i), x, y))
        {
            return {.id = optional_weapons_id::weaponSlotButton + i, .rect = optionalWeapons->weaponSlots.at(i)};
        }
    }

    for (int i = 2; std::cmp_less(i, quick_battle_ui::optionalWeaponsControls); i++)
    {
        const OptionControl * c = &optionalWeapons->controls.at(i);

        if (visible(optionalWeapons, c->id) && contains(c->rect, x, y))
        {
            return {.id = c->id, .rect = c->rect};
        }
    }

    return {};
}

/* First visit inherits the nearest previous chassis of this type. Going back must preserve
   edits on both units. */
bool showUnit(Game * game)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;
    UnitOptionalWeapons * item = &optionalWeapons->items.at(optionalWeapons->current);
    const int key = item->unitType->key;
    int previousUnit = optionalWeapons->current - 1;

    while ((previousUnit >= 0) && (optionalWeapons->items.at(previousUnit).unitType != item->unitType))
    {
        previousUnit--;
    }

    optionalWeapons->weaponSlotCount = 0;

    for (int j = 0; std::cmp_less(j, item->unitType->count); j++)
    {
        if (item->unitType->weapons.at(j) != -1)
        {
            continue;
        }

        const int i = optionalWeapons->weaponSlotCount++;
        const WeaponSlot * weaponSlot = weaponSlotOptions(key, i);

        if (weaponSlot == nullptr)
        {
            return false;
        }

        optionalWeapons->weaponSlots.at(i) = Rect{
            .x = weaponSlot->x,
            .y = weaponSlot->y,
            .w = optional_weapons_layout::weaponSlotWidth,
            .h = optional_weapons_layout::weaponSlotHeight,
        };

        if (item->weapons.at(i) == nullptr)
        {
            item->weapons.at(i) = previousUnit >= 0 ? optionalWeapons->items.at(previousUnit).weapons.at(i)
                                                    : findWeapon(&game->catalogue, weaponSlot->initial);

            if (item->weapons.at(i) == nullptr)
            {
                return false;
            }
        }
    }

    if ((optionalWeapons->weaponSlotCount == 0) || (weaponSlotOptions(key, optionalWeapons->weaponSlotCount) != nullptr))
    {
        return false;
    }

    optionalWeapons->portrait = {};
    std::array<char, optional_weapons_layout::pathBytes> path{};
    text::write(path, "pedia/unit%d.tga", key);
    optionalWeapons->focus = hit(optionalWeapons, game->x, game->y).id;

    if (optionalWeapons->focus == 0)
    {
        optionalWeapons->focus = optional_weapons_id::optionsButton;
    }

    return imageLoad(game->root, path.data(), &optionalWeapons->portrait, true) && selectWeaponSlot(game, 0);
}

void unavailable(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    freeOptionalWeapons(&quickBattleSetup->optionalWeapons);
    game->screen = Screen::Army;
    quickBattleSetup->focus = quick_battle_ui::done;
    strcpy(quickBattleSetup->hint.data(), "Cannot prepare this unit's weapon choices.");
}

} // namespace

/* Collect in company, detachment and unit order, before constructing the units or drawing
   their shield capacities. */
bool openOptionalWeapons(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    OptionalWeapons * optionalWeapons = &quickBattleSetup->optionalWeapons;

    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            const DetachmentCard * card = quickBattleSetup->companies.at(i).cards.at(j);

            if (card == nullptr)
            {
                continue;
            }

            for (int k = 0; k < card->count; k++)
            {
                const UnitType * unitType = card->unitTypes.at(k);

                if ((unitType->flags & unit_type_flag::hasOptionalWeapons) != 0U)
                {
                    optionalWeapons->items.at(optionalWeapons->count++).unitType = unitType;
                }
            }
        }
    }

    if (optionalWeapons->count == 0)
    {
        return false;
    }

    if (!readControls(optionalWeapons->controls.data(),
                      &optionalWeapons->area,
                      game->root,
                      resource(quickBattleSetup->resources.asFile(), "ChoseWeapon"),
                      static_cast<int>(quick_battle_ui::optionalWeaponsControls)) ||
        !showUnit(game))
    {
        unavailable(game);
        return true;
    }

    fitPanel(&optionalWeapons->area);
    game->screen = Screen::OptionalWeapons;
    return true;
}

namespace
{

void list(Game * game, const OptionControl * c)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;
    Surface * surface = &game->surface;
    const bool info = c->id == optional_weapons_id::info;
    const bool focus = c->id == optionalWeapons->focus;
    const int count = info ? optionalWeapons->rows : optionalWeapons->choices;
    const int selected = info ? optionalWeapons->first : optionalWeapons->index;
    const Rect rect = c->rect;
    Rect bar = scroll_bar::listBar(rect);

    if (!info)
    {
        bar.h++;
    }

    fill(surface, rect, quick_battle_ui::paper);
    const int first = info ? optionalWeapons->first : optionalWeapons->top;

    for (int i = first; (i < count) && (i < first + (rect.h / optional_weapons_layout::rowPitch)); i++)
    {
        const int y = rect.y + (13 * (i - first));

        if (info)
        {
            paintText(surface,
                      game->font.asFile(),
                      optionalWeapons->lines.at(i).data(),
                      rect.x + optional_weapons_layout::textInset,
                      y,
                      i == selected ? optional_weapons_id::white : static_cast<int>(quick_battle_ui::light));
        }
        else
        {
            const char * text = optionalWeapons->options.at(i)->name.data();
            fill(surface,
                 Rect{
                     .x = rect.x,
                     .y = y,
                     .w = rect.w - optional_weapons_layout::scrollInsetWithBorder,
                     .h = optional_weapons_layout::rowPitch,
                 },
                 0);
            fill(surface,
                 Rect{
                     .x = rect.x,
                     .y = y,
                     .w = textWidth(game->font.asFile(), text),
                     .h = optional_weapons_layout::rowPitch,
                 },
                 quick_battle_ui::paper);
            paintText(surface,
                      game->font.asFile(),
                      text,
                      rect.x,
                      y,
                      i == selected ? static_cast<int>(quick_battle_ui::light) : optional_weapons_id::white);
        }
    }

    const bool slotSelected =
        !info && (optionalWeapons->focus == optional_weapons_id::weaponSlotButton + optionalWeapons->weaponSlotIndex);
    // Rebinding the list paints the scroll bar over the shared bottom corner.
    bevel(surface, slotSelected ? rect : bar, 1, focus);
    bevel(surface, slotSelected ? bar : rect, 1, focus);
    const int positions = info ? std::max(1, count - optional_weapons_layout::visibleRows + 1) : count;
    scroll_bar::draw(*game, game->setup.scroll, bar, selected, positions, focus);
}

/* The two fixed wells have a medium shadow and dark corner joints.
   Interactive weapon slots instead use the normal raised control bevel. */
void well(Surface * surface, Rect rect)
{
    bevel(surface, rect, 1, true);
    fill(surface, Rect{.x = rect.x + rect.w, .y = rect.y, .w = 1, .h = rect.h + 1}, palette::bevelCorner);
    fill(surface, Rect{.x = rect.x, .y = rect.y + rect.h, .w = rect.w, .h = 1}, palette::bevelCorner);
    fill(surface, Rect{.x = rect.x - 1, .y = rect.y + rect.h, .w = 1, .h = 1}, quick_battle_ui::dim);
    fill(surface, Rect{.x = rect.x + rect.w, .y = rect.y - 1, .w = 1, .h = 1}, quick_battle_ui::dim);
}

} // namespace

void drawOptionalWeapons(Game * game)
{
    auto * quickBattleSetup = game->quickBattleSetup.get();
    OptionalWeapons * optionalWeapons = &quickBattleSetup->optionalWeapons;
    const UnitOptionalWeapons * item = &optionalWeapons->items.at(optionalWeapons->current);
    Surface * surface = &game->surface;
    framePanel(game, optionalWeapons->area, game->session.armyType == army_type::ork ? &game->ork_panel : &game->panel);
    const Rect portrait = {.x = 20, .y = 85, .w = 384, .h = 280};
    tile(surface, portrait, &optionalWeapons->portrait);
    well(surface, portrait);
    const Rect stats = {.x = 423, .y = 223, .w = 200, .h = 60};
    fill(surface, stats, 0);
    well(surface, stats);
    std::array<char, quick_battle_ui::lineBytes> text{};
    const Reader labels = resource(quickBattleSetup->resources.asFile(), "ChWpnStr");

    for (int i = 0; i < 2; i++)
    {
        if (message(labels, optional_weapons_layout::firstLabel + i, text.data(), sizeof text))
        {
            paintText(surface,
                      game->setup.small_font.asFile(),
                      text.data(),
                      optional_weapons_layout::labelLeft,
                      optional_weapons_layout::labelTop + (optional_weapons_layout::labelPitch * i),
                      quick_battle_ui::light);
        }
    }

    paintText(surface,
              game->setup.small_font.asFile(),
              item->unitType->name.data(),
              optional_weapons_layout::valueLeft,
              optional_weapons_layout::labelTop,
              optional_weapons_id::white);
    text::write(text, "%d / %d", optionalWeapons->current + 1, optionalWeapons->count);
    paintText(surface,
              game->setup.small_font.asFile(),
              text.data(),
              optional_weapons_layout::valueLeft,
              optional_weapons_layout::secondLine,
              optional_weapons_id::white);
    fill(surface,
         Rect{
             .x = optional_weapons_layout::lineLeft,
             .y = optional_weapons_layout::lineTop,
             .w = optional_weapons_layout::lineWidth,
             .h = 1,
         },
         optional_weapons_layout::lineColour);
    const std::array<int, 5> keys = {{1040, 1050, 1045, 1060, 1070}};
    const std::array<int, 5> x = {{426, 531, 561, 575, 604}};
    const Reader columns = resource(quickBattleSetup->resources.asFile(), "EncycStr");

    for (int i = 0; i < optional_weapons_layout::columnCount; i++)
    {
        if (message(columns, keys.at(i), text.data(), sizeof text))
        {
            paintText(surface,
                      game->setup.small_font.asFile(),
                      text.data(),
                      x.at(i),
                      optional_weapons_layout::columnTop,
                      quick_battle_ui::light);
        }
    }

    weaponStats(game,
                optionalWeapons->options.at(optionalWeapons->index),
                1,
                item->unitType->baseHitChance.at(optionalWeapons->weaponSlotIndex),
                optional_weapons_layout::labelLeft,
                optional_weapons_layout::weaponSlotTop);
    centre(game,
           game->font.asFile(),
           optionalWeapons->controls.front().label.front().data(),
           optional_weapons_layout::centre,
           optional_weapons_layout::titleTop,
           quick_battle_ui::light);
    strcpy(text.data(), optionalWeapons->controls.at(1).label.front().data());
    const char * last = strrchr(text.data(), ' ');

    if (last != nullptr)
    {
        char & suffix = text.at(static_cast<size_t>(last - text.data()) + 1);
        centre(game,
               game->font.asFile(),
               &suffix,
               optional_weapons_layout::centre,
               optional_weapons_layout::suffixTop,
               quick_battle_ui::light);
        suffix = 0;
    }

    centre(game,
           game->font.asFile(),
           text.data(),
           optional_weapons_layout::centre,
           optional_weapons_layout::captionTop,
           quick_battle_ui::light);

    for (int i = 2; std::cmp_less(i, quick_battle_ui::optionalWeaponsControls); i++)
    {
        const OptionControl * c = &optionalWeapons->controls.at(i);

        if (c->type == optional_weapons_layout::listType)
        {
            list(game, c);
        }
        else if (visible(optionalWeapons, c->id))
        {
            const int frame = game->pressed == c->id ? 2 : static_cast<int>(optionalWeapons->focus == c->id);
            blit(surface, &c->art, frame, c->rect.x, c->rect.y, true);
        }
    }

    for (int i = 0; i < optionalWeapons->weaponSlotCount; i++)
    {
        const Rect rect = optionalWeapons->weaponSlots.at(i);
        const char * label = item->weapons.at(i)->name.data();
        fill(surface, rect, 0);
        bevel(surface, rect, 1, true);
        const int width = textWidth(game->font.asFile(), label);
        fill(surface,
             Rect{
                 .x = rect.x + optional_weapons_layout::weaponSlotCentre - (width / 2),
                 .y = rect.y + 4,
                 .w = width,
                 .h = optional_weapons_layout::rowPitch,
             },
             quick_battle_ui::paper);
        centre(game,
               game->font.asFile(),
               label,
               rect.x + optional_weapons_layout::weaponSlotCentre,
               rect.y + 4,
               i == optionalWeapons->weaponSlotIndex ? quick_battle_ui::light : quick_battle_ui::dim);
    }
}

namespace
{

void activate(Game * game, int id)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;

    if (id == optional_weapons_id::optionsButton)
    {
        optionalWeapons->items.at(optionalWeapons->current).weapons.at(optionalWeapons->weaponSlotIndex) =
            optionalWeapons->options.at(optionalWeapons->index);
    }
    else if ((id >= optional_weapons_id::weaponSlotButton) &&
             (id < optional_weapons_id::weaponSlotButton + optionalWeapons->weaponSlotCount))
    {
        clickSound(game);
        if (!selectWeaponSlot(game, id - optional_weapons_id::weaponSlotButton))
        {
            unavailable(game);
        }
    }
    else if (visible(optionalWeapons, id))
    {
        if (id == quick_battle_ui::done)
        {
            clickSound(game);
            finishArmy(game);
        }
        else if ((id == optional_weapons_id::next) || (id == optional_weapons_id::previous))
        {
            clickSound(game);
            optionalWeapons->current += id == optional_weapons_id::next ? 1 : -1;

            if (!showUnit(game))
            {
                unavailable(game);
            }
        }
    }
}

void pressOptionalWeaponsList(Game & game, int id, Rect rect)
{
    auto & optionalWeapons = game.quickBattleSetup->optionalWeapons;
    const bool info = id == optional_weapons_id::info;

    if (game.x >= rect.x + rect.w - optional_weapons_layout::scrollInsetWithBorder)
    {
        Rect bar = scroll_bar::listBar(rect);

        if (info)
        {
            scroll_bar::press(game,
                              bar,
                              optionalWeapons.first,
                              optionalWeapons.rows - optional_weapons_layout::visibleRows + 1,
                              optional_weapons_layout::visibleRows,
                              [](Game & owner, int row) { owner.quickBattleSetup->optionalWeapons.first = row; });
        }
        else
        {
            bar.h++;
            scroll_bar::press(game,
                              bar,
                              optionalWeapons.index,
                              optionalWeapons.choices,
                              rect.h / optional_weapons_layout::rowPitch,
                              [](Game & owner, int row) { preview(&owner, row); });
        }
    }
    else if (!info)
    {
        preview(&game, optionalWeapons.top + ((game.y - rect.y) / optional_weapons_layout::rowPitch));
    }
    else if (optionalWeapons.rows > optional_weapons_layout::visibleRows)
    {
        const int next = optionalWeapons.first + (game.y < optional_weapons_layout::pageSplit ? -1 : 1);
        optionalWeapons.first = std::clamp(next, 0, optionalWeapons.rows - optional_weapons_layout::visibleRows);
    }
}

} // namespace

void optionalWeaponsInput(Game * game, Input input)
{
    OptionalWeapons * optionalWeapons = &game->quickBattleSetup->optionalWeapons;

    if (input.type == EventType::Key)
    {
        switch (input.key)
        {
            case key_code::keyUp:
                preview(game, optionalWeapons->index - 1);
                break;

            case key_code::keyDown:
                preview(game, optionalWeapons->index + 1);
                break;

            case key_code::keyHome:
                preview(game, 0);
                break;

            case key_code::keyEnd:
                preview(game, optionalWeapons->choices - 1);
                break;

            case key_code::enter:
                activate(game, optionalWeapons->focus);
                break;

            case 'n':
                activate(game, optional_weapons_id::next);
                break;

            case 'b':
                activate(game, optional_weapons_id::previous);
                break;

            case 'd':
                activate(game, quick_battle_ui::done);
                break;

            default:
                break;
        }

        return;
    }

    game->x = input.x;
    game->y = input.y;
    const auto [id, rect] = hit(optionalWeapons, input.x, input.y);

    if (id != 0)
    {
        optionalWeapons->focus = id;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = id;

        if ((id == optional_weapons_id::optionsButton) || (id == optional_weapons_id::info))
        {
            pressOptionalWeaponsList(*game, id, rect);
        }
    }
    else if (input.type == EventType::Up)
    {
        if ((id != 0) && (id != optional_weapons_id::optionsButton) && (id == game->pressed))
        {
            activate(game, id);
        }

        game->pressed = 0;
    }
}
