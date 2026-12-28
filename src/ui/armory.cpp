#include "fl/battle/army.hpp"
#include "fl/battle/mounts.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "ui/quick.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace armory_layout
{

constexpr int pathBytes = 48;
constexpr int maxCharacters = 79;
constexpr int textWidth = 172;
constexpr int mountWidth = 200;
constexpr int mountHeight = 20;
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
constexpr int mountTop = 273;
constexpr int centre = 320;
constexpr int titleTop = 68;
constexpr int suffixTop = 387;
constexpr int captionTop = 374;
constexpr int listType = 6;
constexpr int mountCentre = 100;
constexpr int visibleRows = 10;
constexpr int pageSplit = 150;

} // namespace armory_layout

namespace armory_id
{

constexpr int previous = 100;
constexpr int next = previous + 1;
constexpr int info = 200;
constexpr int optionsButton = 210;
constexpr int mountButton = 600;
constexpr int white = 0x7fff;

} // namespace armory_id

void freeArmory(Armory * armory)
{
    *armory = Armory{};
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
    Armory * armory = &game->quick->armory;

    if ((index < 0) || (index >= armory->choices))
    {
        return;
    }

    armory->index = index;
    const int visibleRows = armory->controls.at(2).rect.h / 13;

    armory->top = std::min(index, armory->top);

    if (index >= armory->top + visibleRows)
    {
        armory->top = index + 1 - visibleRows;
    }

    std::array<char, armory_layout::pathBytes> path{};
    text::write(path, "pedia/weap%d.txt", armory->options.at(index)->key);
    Asset file;

    if (!readAsset(game->root, path.data(), &file))
    {
        return;
    }

    armory->first = armory->rows = 0;
    size_t start = 0;

    while ((start < file.size) && std::cmp_less(armory->rows, quick_ui::armoryLines))
    {
        auto & line = armory->lines.at(armory->rows++);
        int n = 0;
        int space = 0;

        while ((start < file.size) && (n < armory_layout::maxCharacters))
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

            if ((textWidth(game->font.asFile(), line.data()) > armory_layout::textWidth) && (space != 0))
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

bool selectMount(Game * game, int slot)
{
    Armory * armory = &game->quick->armory;
    const Loadout * item = &armory->items.at(armory->current);
    const Mount * mount = mountOptions(item->unitType->key, slot);

    if (mount == nullptr)
    {
        return false;
    }

    armory->slot = slot;
    armory->choices = armory->top = 0;

    for (const auto & option : mount->options)
    {
        if (option.key == 0)
        {
            break;
        }

        const Weapon * weapon = findWeapon(&game->catalogue, option.key);

        if ((weapon == nullptr) || std::cmp_greater_equal(armory->choices, quick_ui::mountOptions))
        {
            return false;
        }

        if ((mount->classes & weapon->flags) == 0U)
        {
            continue;
        }

        armory->options.at(armory->choices++) = weapon;
    }

    std::ranges::stable_sort(std::span{armory->options}.first(armory->choices), optionOrder);

    for (int i = 0; i < armory->choices; i++)
    {
        if (armory->options.at(i) != item->weapons.at(slot))
        {
            continue;
        }

        preview(game, i);
        return true;
    }

    return false;
}

bool visible(const Armory * armory, int id)
{
    if (id == armory_id::previous)
    {
        return armory->current > 0;
    }

    if (id == armory_id::next)
    {
        return armory->current + 1 < armory->count;
    }

    if (id == quick_ui::done)
    {
        return armory->current + 1 == armory->count;
    }

    return true;
}

bool contains(Rect rect, int x, int y)
{
    return (x >= rect.x) && (x < rect.x + rect.w) && (y >= rect.y) && (y < rect.y + rect.h);
}

struct ArmoryHit
{
    int id{};
    Rect rect{};
};

ArmoryHit hit(const Armory * armory, int x, int y)
{
    for (int i = 0; i < armory->slots; i++)
    {
        if (contains(armory->mounts.at(i), x, y))
        {
            return {.id = armory_id::mountButton + i, .rect = armory->mounts.at(i)};
        }
    }

    for (int i = 2; std::cmp_less(i, quick_ui::armoryControls); i++)
    {
        const OptionControl * c = &armory->controls.at(i);

        if (visible(armory, c->id) && contains(c->rect, x, y))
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
    Armory * armory = &game->quick->armory;
    Loadout * item = &armory->items.at(armory->current);
    const int key = item->unitType->key;
    int prev = armory->current - 1;

    while ((prev >= 0) && (armory->items.at(prev).unitType != item->unitType))
    {
        prev--;
    }

    armory->slots = 0;

    for (int j = 0; std::cmp_less(j, item->unitType->count); j++)
    {
        if (item->unitType->weapons.at(j) != -1)
        {
            continue;
        }

        const int i = armory->slots++;
        const Mount * mount = mountOptions(key, i);

        if (mount == nullptr)
        {
            return false;
        }

        armory->mounts.at(i) =
            Rect{.x = mount->x, .y = mount->y, .w = armory_layout::mountWidth, .h = armory_layout::mountHeight};

        if (item->weapons.at(i) == nullptr)
        {
            item->weapons.at(i) =
                prev >= 0 ? armory->items.at(prev).weapons.at(i) : findWeapon(&game->catalogue, mount->initial);

            if (item->weapons.at(i) == nullptr)
            {
                return false;
            }
        }
    }

    if ((armory->slots == 0) || (mountOptions(key, armory->slots) != nullptr))
    {
        return false;
    }

    armory->portrait = {};
    std::array<char, armory_layout::pathBytes> path{};
    text::write(path, "pedia/unit%d.tga", key);
    armory->focus = hit(armory, game->x, game->y).id;

    if (armory->focus == 0)
    {
        armory->focus = armory_id::optionsButton;
    }

    return imageLoad(game->root, path.data(), &armory->portrait, true) && selectMount(game, 0);
}

void unavailable(Game * game)
{
    auto * quick = game->quick.get();
    freeArmory(&quick->armory);
    game->screen = Screen::Army;
    quick->focus = quick_ui::done;
    strcpy(quick->hint.data(), "Cannot prepare this unit's weapon choices.");
}

} // namespace

/* Collect in company, detachment and unit order, before constructing the units or drawing
   their shield capacities. */
bool openArmory(Game * game)
{
    auto * quick = game->quick.get();
    Armory * armory = &quick->armory;

    for (int i = 0; i < 4; i++)
    {
        for (int j = 0; j < 4; j++)
        {
            const DetachmentCard * card = quick->companies.at(i).cards.at(j);

            if (card == nullptr)
            {
                continue;
            }

            for (int k = 0; k < card->count; k++)
            {
                const UnitType * unitType = card->unitTypes.at(k);

                if ((unitType->flags & unit_type_flag::configurable) != 0U)
                {
                    armory->items.at(armory->count++).unitType = unitType;
                }
            }
        }
    }

    if (armory->count == 0)
    {
        return false;
    }

    if (!readControls(armory->controls.data(),
                      &armory->area,
                      game->root,
                      resource(quick->resources.asFile(), "ChoseWeapon"),
                      static_cast<int>(quick_ui::armoryControls)) ||
        !showUnit(game))
    {
        unavailable(game);
        return true;
    }

    fitPanel(&armory->area);
    game->screen = Screen::Loadout;
    return true;
}

namespace
{

void list(Game * game, const OptionControl * c)
{
    Armory * armory = &game->quick->armory;
    Surface * surface = &game->surface;
    const bool info = c->id == armory_id::info;
    const bool focus = c->id == armory->focus;
    const int count = info ? armory->rows : armory->choices;
    const int selected = info ? armory->first : armory->index;
    const Rect rect = c->rect;
    Rect bar = scroll_bar::listBar(rect);

    if (!info)
    {
        bar.h++;
    }

    fill(surface, rect, quick_ui::paper);
    const int first = info ? armory->first : armory->top;

    for (int i = first; (i < count) && (i < first + (rect.h / armory_layout::rowPitch)); i++)
    {
        const int y = rect.y + (13 * (i - first));

        if (info)
        {
            paintText(surface,
                      game->font.asFile(),
                      armory->lines.at(i).data(),
                      rect.x + armory_layout::textInset,
                      y,
                      i == selected ? armory_id::white : static_cast<int>(quick_ui::light));
        }
        else
        {
            const char * text = armory->options.at(i)->name.data();
            fill(surface,
                 Rect{.x = rect.x, .y = y, .w = rect.w - armory_layout::scrollInsetWithBorder, .h = armory_layout::rowPitch},
                 0);
            fill(surface,
                 Rect{.x = rect.x, .y = y, .w = textWidth(game->font.asFile(), text), .h = armory_layout::rowPitch},
                 quick_ui::paper);
            paintText(surface,
                      game->font.asFile(),
                      text,
                      rect.x,
                      y,
                      i == selected ? static_cast<int>(quick_ui::light) : armory_id::white);
        }
    }

    bevel(surface, bar, 1, focus);
    const int positions = info ? std::max(1, count - armory_layout::visibleRows + 1) : count;
    scroll_bar::draw(*game, game->setup.scroll, bar, selected, positions, focus);
    bevel(surface, rect, 1, focus);
}

/* The two fixed wells have a medium shadow and dark corner joints.
   Interactive slots instead use the normal raised control bevel. */
void well(Surface * surface, Rect rect)
{
    bevel(surface, rect, 1, true);
    fill(surface, Rect{.x = rect.x + rect.w, .y = rect.y, .w = 1, .h = rect.h + 1}, palette::bevelCorner);
    fill(surface, Rect{.x = rect.x, .y = rect.y + rect.h, .w = rect.w, .h = 1}, palette::bevelCorner);
    fill(surface, Rect{.x = rect.x - 1, .y = rect.y + rect.h, .w = 1, .h = 1}, quick_ui::dim);
    fill(surface, Rect{.x = rect.x + rect.w, .y = rect.y - 1, .w = 1, .h = 1}, quick_ui::dim);
}

} // namespace

void drawArmory(Game * game)
{
    auto * quick = game->quick.get();
    Armory * armory = &quick->armory;
    const Loadout * item = &armory->items.at(armory->current);
    Surface * surface = &game->surface;
    framePanel(game, armory->area, game->session.armyType == army_type::ork ? &game->ork_panel : &game->panel);
    const Rect portrait = {.x = 20, .y = 85, .w = 384, .h = 280};
    tile(surface, portrait, &armory->portrait);
    well(surface, portrait);
    const Rect stats = {.x = 423, .y = 223, .w = 200, .h = 60};
    fill(surface, stats, 0);
    well(surface, stats);
    std::array<char, quick_ui::lineBytes> text{};
    const Reader labels = resource(quick->resources.asFile(), "ChWpnStr");

    for (int i = 0; i < 2; i++)
    {
        if (message(labels, armory_layout::firstLabel + i, text.data(), sizeof text))
        {
            paintText(surface,
                      game->setup.small_font.asFile(),
                      text.data(),
                      armory_layout::labelLeft,
                      armory_layout::labelTop + (armory_layout::labelPitch * i),
                      quick_ui::light);
        }
    }

    paintText(surface,
              game->setup.small_font.asFile(),
              item->unitType->name.data(),
              armory_layout::valueLeft,
              armory_layout::labelTop,
              armory_id::white);
    text::write(text, "%d / %d", armory->current + 1, armory->count);
    paintText(surface,
              game->setup.small_font.asFile(),
              text.data(),
              armory_layout::valueLeft,
              armory_layout::secondLine,
              armory_id::white);
    fill(surface,
         Rect{.x = armory_layout::lineLeft, .y = armory_layout::lineTop, .w = armory_layout::lineWidth, .h = 1},
         armory_layout::lineColour);
    const std::array<int, 5> keys = {{1040, 1050, 1045, 1060, 1070}};
    const std::array<int, 5> x = {{426, 531, 561, 575, 604}};
    const Reader columns = resource(quick->resources.asFile(), "EncycStr");

    for (int i = 0; i < armory_layout::columnCount; i++)
    {
        if (message(columns, keys.at(i), text.data(), sizeof text))
        {
            paintText(
                surface, game->setup.small_font.asFile(), text.data(), x.at(i), armory_layout::columnTop, quick_ui::light);
        }
    }

    weaponStats(game,
                armory->options.at(armory->index),
                1,
                item->unitType->second.at(armory->slot),
                armory_layout::labelLeft,
                armory_layout::mountTop);
    centre(game,
           game->font.asFile(),
           armory->controls.front().label.front().data(),
           armory_layout::centre,
           armory_layout::titleTop,
           quick_ui::light);
    strcpy(text.data(), armory->controls.at(1).label.front().data());
    const char * last = strrchr(text.data(), ' ');

    if (last != nullptr)
    {
        char & suffix = text.at(static_cast<size_t>(last - text.data()) + 1);
        centre(game, game->font.asFile(), &suffix, armory_layout::centre, armory_layout::suffixTop, quick_ui::light);
        suffix = 0;
    }

    centre(game, game->font.asFile(), text.data(), armory_layout::centre, armory_layout::captionTop, quick_ui::light);

    for (int i = 2; std::cmp_less(i, quick_ui::armoryControls); i++)
    {
        const OptionControl * c = &armory->controls.at(i);

        if (c->type == armory_layout::listType)
        {
            list(game, c);
        }
        else if (visible(armory, c->id))
        {
            const int frame = game->pressed == c->id ? 2 : static_cast<int>(armory->focus == c->id);
            blit(surface, &c->art, frame, c->rect.x, c->rect.y, true);
        }
    }

    for (int i = 0; i < armory->slots; i++)
    {
        const Rect rect = armory->mounts.at(i);
        const char * label = item->weapons.at(i)->name.data();
        fill(surface, rect, 0);
        bevel(surface, rect, 1, true);
        const int width = textWidth(game->font.asFile(), label);
        fill(surface,
             Rect{
                 .x = rect.x + armory_layout::mountCentre - (width / 2),
                 .y = rect.y + 4,
                 .w = width,
                 .h = armory_layout::rowPitch,
             },
             quick_ui::paper);
        centre(game,
               game->font.asFile(),
               label,
               rect.x + armory_layout::mountCentre,
               rect.y + 4,
               i == armory->slot ? quick_ui::light : quick_ui::dim);
    }
}

namespace
{

void activate(Game * game, int id)
{
    Armory * armory = &game->quick->armory;

    if (id == armory_id::optionsButton)
    {
        armory->items.at(armory->current).weapons.at(armory->slot) = armory->options.at(armory->index);
    }
    else if ((id >= armory_id::mountButton) && (id < armory_id::mountButton + armory->slots))
    {
        if (!selectMount(game, id - armory_id::mountButton))
        {
            unavailable(game);
        }
    }
    else if (visible(armory, id))
    {
        if (id == quick_ui::done)
        {
            finishArmy(game);
        }
        else if ((id == armory_id::next) || (id == armory_id::previous))
        {
            armory->current += id == armory_id::next ? 1 : -1;

            if (!showUnit(game))
            {
                unavailable(game);
            }
        }
    }
}

void pressArmoryList(Game & game, int id, Rect rect)
{
    auto & armory = game.quick->armory;
    const bool info = id == armory_id::info;

    if (game.x >= rect.x + rect.w - armory_layout::scrollInsetWithBorder)
    {
        Rect bar = scroll_bar::listBar(rect);

        if (info)
        {
            scroll_bar::press(game,
                              bar,
                              armory.first,
                              armory.rows - armory_layout::visibleRows + 1,
                              armory_layout::visibleRows,
                              [](Game & owner, int row) { owner.quick->armory.first = row; });
        }
        else
        {
            bar.h++;
            scroll_bar::press(game,
                              bar,
                              armory.index,
                              armory.choices,
                              rect.h / armory_layout::rowPitch,
                              [](Game & owner, int row) { preview(&owner, row); });
        }
    }
    else if (!info)
    {
        preview(&game, armory.top + ((game.y - rect.y) / armory_layout::rowPitch));
    }
    else if (armory.rows > armory_layout::visibleRows)
    {
        const int next = armory.first + (game.y < armory_layout::pageSplit ? -1 : 1);
        armory.first = std::clamp(next, 0, armory.rows - armory_layout::visibleRows);
    }
}

} // namespace

void armoryInput(Game * game, Input input)
{
    Armory * armory = &game->quick->armory;

    if (input.type == EventType::Key)
    {
        switch (input.key)
        {
            case key_code::keyUp:
                preview(game, armory->index - 1);
                break;

            case key_code::keyDown:
                preview(game, armory->index + 1);
                break;

            case key_code::keyHome:
                preview(game, 0);
                break;

            case key_code::keyEnd:
                preview(game, armory->choices - 1);
                break;

            case key_code::enter:
                activate(game, armory->focus);
                break;

            case 'n':
                activate(game, armory_id::next);
                break;

            case 'b':
                activate(game, armory_id::previous);
                break;

            case 'd':
                activate(game, quick_ui::done);
                break;

            default:
                break;
        }

        return;
    }

    game->x = input.x;
    game->y = input.y;
    const auto [id, rect] = hit(armory, input.x, input.y);

    if (id != 0)
    {
        armory->focus = id;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = id;

        if ((id == armory_id::optionsButton) || (id == armory_id::info))
        {
            pressArmoryList(*game, id, rect);
        }
    }
    else if (input.type == EventType::Up)
    {
        if ((id != 0) && (id != armory_id::optionsButton) && (id == game->pressed))
        {
            activate(game, id);
        }

        game->pressed = 0;
    }
}
