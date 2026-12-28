#include "fl/battle/army.hpp"
#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/save.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/battle_view.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <print>
#include <string_view>
#include <utility>

namespace picker_layout
{

constexpr int controlTailBytes = 14;
constexpr int minimumWidth = 32;
constexpr int minimumHeight = 13;
constexpr int controls = 23;
constexpr int listType = 6;
constexpr int minimumListHeight = 60;
constexpr unsigned reinforced = 16U;
constexpr int playerMessage = 1011;
constexpr int initialOffset = 11;
constexpr int scrollWidth = 18;
constexpr int activeRow = 0x3000;
constexpr int textInset = 5;
constexpr int mapControl = 114;
constexpr int blinkMs = 200;
constexpr int maximumName = 23;

} // namespace picker_layout

namespace picker_id
{

constexpr int edit = 221;
constexpr int listControl = 220;
constexpr int cancel = 2102;
constexpr int load = 2098;
constexpr int save = 2105;
constexpr int row = 20;

} // namespace picker_id

namespace
{

bool readField(Reader * reader, int type, int id, Rect * rect)
{
    if ((binary::signedDword(reader) != type) || (binary::signedDword(reader) != id))
    {
        return false;
    }

    rect->x = binary::signedDword(reader);
    rect->y = binary::signedDword(reader);
    rect->w = binary::signedDword(reader);
    rect->h = binary::signedDword(reader);
    return (take(reader, picker_layout::controlTailBytes) != nullptr) && (rect->w >= picker_layout::minimumWidth) &&
           (rect->h >= picker_layout::minimumHeight) && (static_cast<unsigned>(rect->w) <= canvas::width) &&
           (static_cast<unsigned>(rect->h) <= canvas::height) &&
           (static_cast<unsigned>(rect->x) <= static_cast<unsigned>(canvas::width - rect->w)) &&
           (static_cast<unsigned>(rect->y) <= static_cast<unsigned>(canvas::height - rect->h));
}

bool controls(Picker * picker, const char * root, Reader reader)
{
    Rect * rect = &picker->bounds;
    rect->x = word(&reader);
    rect->y = word(&reader);
    rect->w = word(&reader);
    rect->h = word(&reader);
    word(&reader);

    if ((rect->w < picker_layout::minimumWidth) || (rect->h < picker_layout::minimumWidth) ||
        (rect->x + rect->w > canvas::width) || (rect->y + rect->h > canvas::height) || (word(&reader) != 4))
    {
        return false;
    }

    fitPanel(rect);
    return readField(&reader, 4, picker_id::edit, &picker->edit) && (dword(&reader) == picker_layout::controls) &&
           readField(&reader, picker_layout::listType, picker_id::listControl, &picker->list) &&
           (picker->list.h >= picker_layout::minimumListHeight) && readButton(picker->buttons.data(), root, &reader) &&
           (picker->buttons.front().command == picker_id::cancel) && readButton(&picker->buttons.at(1), root, &reader) &&
           (picker->buttons.at(1).command == (picker->saving ? picker_id::save : picker_id::load)) &&
           imageLoad(root, "bin/scroll.img", &picker->scroll, false) &&
           imageLoad(root, "tga/im1.tga", &picker->wallpaper, true);
}

} // namespace

void freePicker(Picker * picker)
{
    *picker = Picker{};
}

namespace
{

void choose(Picker * picker, int index, bool copy)
{
    if ((index < 0) || (index >= picker->count))
    {
        return;
    }

    picker->index = index;

    picker->first = std::min(index, picker->first);

    if (index >= picker->first + (picker->list.h / picker_id::row))
    {
        picker->first = index + 1 - (picker->list.h / picker_id::row);
    }

    if (copy)
    {
        strcpy(picker->title.data(), picker->rows.at(index).title.data());
        picker->cursor = static_cast<int>(strlen(picker->title.data()));
        picker->selected = picker->editing;
        picker->caret = false;
    }
}

} // namespace

namespace
{

void selectInitialSaveSlot(const Game * game, bool saving, Picker * picker)
{
    picker->count = static_cast<int>(picker->rows.size());
    picker->editing =
        (saving && (game->session.strategicMap || ((game->session.flags & picker_layout::reinforced) != 0) ||
                    ((game->session.campaignRegimentCount != 0) && !game->session.restored) || (picker->count == 1) ||
                    ((picker->count == 2) && (picker->rows.at(1).saveSlotNumber == 0)))) ||
        (!saving && (picker->count != 0) &&
         (((game->session.flags & session_flag::quickBattle) != 0) ||
          ((picker->parent == Screen::Menu) && game->strategicMapTitleFocus)));
    choose(picker, 0, true);

    if (picker->editing && ((picker->parent == Screen::Menu) ||
                            ((picker->parent == Screen::StrategicMap) && (game->nextUnitId != 0U) &&
                             (game->session.viewer == 0) && ((game->session.flags & picker_layout::reinforced) == 0)) ||
                            ((picker->parent == Screen::Battle) && game->extra_clock_env &&
                             ((game->session.flags & session_flag::quickBattle) != 0) && (picker->count == 1))))
    {
        picker->caret = true;
    }
}

} // namespace

void openPicker(Game * game, bool saving)
{
    Picker * picker = &game->picker;
    picker->parent = game->screen;
    picker->saving = saving;
    Asset resourceFile;

    if (!readAsset(game->root, "spmarine.res", &resourceFile))
    {
        return;
    }

    bool ok = controls(picker, game->root, resource(resourceFile.asFile(), saving ? "SaveDlg" : "LoadDlg"));
    resourceFile = {};

    if (!ok)
    {
        goto fail;
    }

    if (saving)
    {
        if (!readAsset(game->root, "globstr.res", &resourceFile))
        {
            goto fail;
        }

        ok = message(resource(resourceFile.asFile(), "Strings"),
                     picker_layout::playerMessage,
                     picker->placeholder.data(),
                     sizeof picker->placeholder);
        resourceFile = {};

        if (!ok)
        {
            goto fail;
        }

        try
        {
            picker->rows.emplace_back();
        }
        catch (const std::bad_alloc &)
        {
            goto fail;
        }
        strcpy(picker->rows.front().title.data(), picker->placeholder.data());
    }

    if (!listSaveSlots(game->saves, picker->rows, &picker->highest))
    {
        goto fail;
    }

    selectInitialSaveSlot(game, saving, picker);

    if (game->session.battle)
    {
        picker->owners.allocate(viewport::paddedArea);

        if (!picker->owners)
        {
            goto fail;
        }

        for (size_t i = 0; i < viewport::paddedArea; i++)
        {
            picker->owners.at(i) = game->session.view.overlay.at(i).owner;
        }

        game->session.flags |= session_flag::tacticalSave;
    }
    else
    {
        game->session.armyType = army_type::imperial;
    }

    game->screen = saving ? Screen::SaveSlot : Screen::LoadSlot;
    game->pressed = game->focus = 0;
    return;
fail:
    freePicker(picker);
    strcpy(game->notice.data(), "Cannot open save directory or dialog.");
}

namespace
{

void drawEdit(Game * game)
{
    Picker * picker = &game->picker;
    Surface * surface = &game->surface;
    const Rect rect = picker->edit;
    const bool focus = picker->editing && (game->screen != Screen::SaveSlotError);
    bevel(surface, rect, 1, !focus);
    bevel(surface, rect, 2, focus);
    fill(surface, rect, palette::paper);
    const int h = art::fontHeight(game->font);
    const int y = rect.y + ((rect.h - h) / 2);
    const bool selected = picker->selected && focus;

    if (selected)
    {
        fill(surface,
             Rect{.x = rect.x, .y = y, .w = textWidth(game->font.asFile(), picker->title.data()), .h = h},
             palette::light);
    }

    paintText(surface, game->font.asFile(), picker->title.data(), rect.x, y, selected ? palette::paper : palette::light);

    if (focus && picker->caret)
    {
        std::array<char, record_size::titleBytes> prefix{};
        strcpy(prefix.data(), picker->title.data());
        prefix.at(picker->cursor) = 0;
        std::array<char, 2> code = {{(picker->title.at(picker->cursor) != 0) ? picker->title.at(picker->cursor) : 'H', 0}};
        fill(surface,
             Rect{
                 .x = rect.x + textWidth(game->font.asFile(), prefix.data()),
                 .y = y + h - (h / 4),
                 .w = textWidth(game->font.asFile(), code.data()),
                 .h = h / 4,
             },
             palette::light);
    }
}

void exposeRow(Game * game,
               const Picker * picker,
               const Rect & rect,
               const Rect & edit,
               const Rect & prompt,
               const BattleView & view,
               int y)
{
    int last = -picker_layout::initialOffset;

    for (int x = rect.x; (x < rect.x + rect.w) && (x < game->session.map.viewWidth()); x++)
    {
        const int position = (y * canvas::width) + x;
        const int before = picker->owners.at(position);
        const int after = game->session.view.overlay.at(position).owner;

        if (((before == 0) || !picker->changed.at(before - 1)) && ((after == 0) || !picker->changed.at(after - 1)))
        {
            continue;
        }

        const int start = x - last <= 10 ? last + 1 : x;

        for (int i = start; i <= x; i++)
        {
            if ((i >= prompt.x) && (i < prompt.x + prompt.w) && (y >= prompt.y) && (y < prompt.y + prompt.h))
            {
                continue;
            }

            if ((game->screen != Screen::SaveSlotError) && (y >= edit.y - 2) && (y < edit.y + edit.h + 2) &&
                (i >= edit.x - 2) && (i < edit.x + edit.w + 2))
            {
                continue;
            }

            game->surface.pixels.at(y).at(i) = view.map_pixels.at(y).at(i);
        }

        last = x;
    }
}

/* The save prompt has no parent. While it is open, previously hidden animation spans
   outside the prompt become visible. Restoring edit focus repaints only the edit and its
   border. */
void exposeChanges(Game * game)
{
    const Picker * picker = &game->picker;
    const Rect rect = picker->bounds;
    const Rect edit = picker->edit;
    const Rect prompt = game->prompt;
    const BattleView & view = *game->session.battleView;

    for (int y = rect.y; (y < rect.y + rect.h) && (y < viewport::height); y++)
    {
        exposeRow(game, picker, rect, edit, prompt, view, y);
    }
}

} // namespace

void drawPicker(Game * game)
{
    Picker * picker = &game->picker;
    Surface * surface = &game->surface;
    drawSaveSlotPanel(game);
    drawEdit(game);
    const Rect rect = picker->list;
    const bool focus = (game->screen != Screen::SaveSlotError) || picker->editing;
    bevel(surface, rect, 1, focus);
    fill(surface, rect, palette::paper);

    for (int i = picker->first; (i < picker->count) && (i < picker->first + (rect.h / picker_id::row)); i++)
    {
        const int y = rect.y + ((i - picker->first) * picker_id::row);
        const bool active = i == picker->index;
        const int border = active ? 0x5248 : 0x3da6;
        int ink = (picker->rows.at(i).version != 0U) ? palette::white : palette::highlight;

        if (!active)
        {
            ink = palette::disabled(ink);
        }

        fill(surface,
             Rect{.x = rect.x, .y = y, .w = rect.w - picker_layout::scrollWidth, .h = picker_id::row},
             active ? picker_layout::activeRow : palette::paper);
        fill(surface, Rect{.x = rect.x, .y = y, .w = rect.w - picker_layout::scrollWidth, .h = 1}, border);
        fill(surface, Rect{.x = rect.x, .y = y + picker_id::row - 1, .w = rect.w - picker_layout::scrollWidth, .h = 1}, border);
        paintText(surface, game->font.asFile(), picker->rows.at(i).title.data(), rect.x + 2, y + picker_layout::textInset, ink);
    }

    const Rect bar = scroll_bar::listBar(rect);
    bevel(surface, bar, 1, focus);
    scroll_bar::draw(*game, picker->scroll, bar, picker->index, picker->count, focus);

    for (int i = 0; i < 2; i++)
    {
        const Button * button = &picker->buttons.at(i);
        blit(surface, &button->art, game->pressed == button->command ? 2 : 0, button->rect.x, button->rect.y, true);
    }

    if (picker->exposed)
    {
        exposeChanges(game);
    }

    if (game->screen == Screen::SaveSlotError)
    {
        drawPrompt(game, picker->problem.data());
    }
}

namespace
{

const char * explain(LoadFailure failure)
{
    switch (failure)
    {
        case LoadFailure::Missing:
            return "This saved game can't be read.";

        case LoadFailure::TooShort:
            return "This saved game is incomplete.";

        case LoadFailure::UnknownVersion:
            return "This saved game is from another version of the game.";

        case LoadFailure::Damaged:
            return "This saved game is damaged.";

        case LoadFailure::ContentMissing:
            return "This saved game needs units or maps that are missing.";

        case LoadFailure::NoMemory:
            return "Not enough memory to load this saved game.";
    }

    std::unreachable();
}

// Empty for the message of the original.
std::string_view explain(SaveFailure failure)
{
    switch (failure)
    {
        case SaveFailure::Busy:
            return "You can't save right now. Finish the current action first.";

        case SaveFailure::Unsupported:
            return "This game can't be saved.";

        case SaveFailure::NotWritable:
            return {};

        case SaveFailure::DiskFull:
            return "The disk is full.";

        case SaveFailure::NotLoadable:
            return "This battle can't be saved. Your old saved game is unchanged.";

        case SaveFailure::NoMemory:
            return "Not enough memory to save the game.";
    }

    std::unreachable();
}

void closePicker(Game * game)
{
    game->screen = game->picker.parent;

    if (game->screen == Screen::StrategicMap)
    {
        StrategicMap * strategicMap = game->session.strategicMap.get();
        strategicMap->clear_hint = true;

        if ((strategicMap->hover != 0) && (strategicMap->hover != picker_layout::mapControl))
        {
            strategicMap->focus = strategicMap->hover;
        }
    }

    freePicker(&game->picker);
    game->pressed = game->focus = 0;

    if (game->session.battle)
    {
        game->session.flags &= ~session_flag::tacticalSave;
    }

    if (game->screen == Screen::Menu)
    {
        game->hover = -2;
    }

    if (game->screen == Screen::Battle)
    {
        game->session.battleView->repaint = true;
        game->session.battleView->hide_hint = true;
        game->notice.front() = 0;
    }
}

// Fills Picker::problem if it fails.
bool trySave(Game * g, Picker * picker, int saveSlotNumber)
{
    constexpr int cannotWrite = 103;
    constexpr int titleNeeded = 10002;
    int original = titleNeeded;

    if (((*picker->title.data()) != 0) && (strcmp(picker->title.data(), picker->placeholder.data()) != 0))
    {
        const auto saved = saveSlot(g, saveSlotNumber, picker->title.data());

        if (saved)
        {
            return true;
        }

        std::println(stderr, "Cannot save the game: {}", saved.error().detail);
        const std::string_view reason = explain(saved.error().kind);

        if (!reason.empty())
        {
            text::write(picker->problem, "%.*s", static_cast<int>(reason.size()), reason.data());
            return false;
        }

        original = cannotWrite;
    }

    Asset resourceFile;
    picker->problem.front() = '\0';

    if (readAsset(g->root, "globstr.res", &resourceFile))
    {
        message(resource(resourceFile.asFile(), "Strings"), original, picker->problem.data(), sizeof picker->problem);
    }

    return false;
}

bool tryLoad(Game * g, Picker * picker, int saveSlotNumber)
{
    const auto loaded = loadSlot(g, saveSlotNumber);

    if (loaded)
    {
        for (const auto & repair : *loaded)
        {
            std::println(stderr, "Repaired {}.dat: {}", saveSlotNumber, repair);
        }

        return true;
    }

    std::println(stderr, "Cannot load {}.dat: {}", saveSlotNumber, loaded.error().detail);
    text::write(picker->problem, "%s", explain(loaded.error().kind));
    return false;
}

void submitSaveSlot(Game * g, Picker * picker)
{
    int saveSlotNumber = picker->rows.at(picker->index).saveSlotNumber;

    if (picker->saving)
    {
        if (picker->index == 0)
        {
            saveSlotNumber = picker->highest + 1;
        }

        if (trySave(g, picker, saveSlotNumber))
        {
            g->strategicMapTitleFocus = (picker->parent == Screen::StrategicMap) && picker->editing;
            closePicker(g);

            if (g->screen == Screen::Options)
            {
                optionsInput(g, Input{.type = EventType::Key, .key = key_code::escape, .x = 0, .y = 0});
            }

            return;
        }

        if (picker->problem.front() == '\0')
        {
            return;
        }
    }
    else if (tryLoad(g, picker, saveSlotNumber))
    {
        g->strategicMapTitleFocus = false;
        freePicker(picker);
        return;
    }

    if (!layoutPrompt(g, picker->problem.data()))
    {
        return;
    }

    g->screen = Screen::SaveSlotError;
    picker->exposed = false;

    if (picker->saving && picker->owners)
    {
        for (int i = 0; i < g->session.count; i++)
        {
            picker->exposed |= picker->changed.at(i);
        }
    }

    g->answers.front().rect.x = (canvas::width - g->answers.front().rect.w) / 2;
    g->focus = g->pressed = 0;
}

void submit(Game * g)
{
    Picker * picker = &g->picker;

    if (picker->count == 0)
    {
        return;
    }

    submitSaveSlot(g, picker);
}

bool inside(Rect rect, int x, int y)
{
    return (x >= rect.x) && (x < rect.x + rect.w) && (y >= rect.y) && (y < rect.y + rect.h);
}

} // namespace

/* The edit cursor has its own 200 ms display clock, independent of the tactical timer
   queue. Moving it hides the old mark. */
void advanceCaret(Picker * picker, uint32_t elapsed)
{
    if (!picker->editing)
    {
        return;
    }

    picker->blink_ms += elapsed;

    if (picker->blink_ms >= picker_layout::blinkMs)
    {
        picker->caret = !picker->caret;
        picker->blink_ms = 0;
    }
}

namespace
{

void editTitle(Picker * picker, int key)
{
    picker->editing = true;
    int n = static_cast<int>(strlen(picker->title.data()));
    int i = picker->cursor;

    if ((key == key_code::keyLeft) && (i != 0))
    {
        i--;
    }
    else if ((key == key_code::keyRight) && (i < n))
    {
        i++;
    }
    else if (key == key_code::keyHome)
    {
        i = 0;
    }
    else if (key == key_code::keyEnd)
    {
        i = n;
    }
    else if ((key == key_code::backspace) && (i != 0))
    {
        memmove(&picker->title.at(i - 1), &picker->title.at(i), n - i + 1);
        i--;
    }
    else if (key == key_code::deleteKey)
    {
        if (picker->selected)
        {
            picker->title.at(i = 0) = 0;
        }
        else if (i < n)
        {
            memmove(&picker->title.at(i), &picker->title.at(i + 1), n - i);
        }
    }
    else if ((key >= ' ') && (key < key_code::deleteKey))
    {
        if (picker->selected)
        {
            picker->title.at(n = i = 0) = 0;
        }

        if (n < picker_layout::maximumName)
        {
            memmove(&picker->title.at(i + 1), &picker->title.at(i), n - i + 1);
            picker->title.at(i++) = static_cast<char>(key);
        }
    }

    picker->cursor = i;

    if (picker->caret)
    {
        picker->blink_ms = 0;
    }
}

void edit(Picker * picker, int key)
{
    editTitle(picker, key);

    picker->selected = picker->caret = false;

    if (!picker->saving && (picker->title.front() != 0))
    {
        for (int k = 0; k < picker->count; k++)
        {
            if (strncmp(
                    picker->rows.at(k).title.data(), picker->title.data(), static_cast<int>(strlen(picker->title.data()))) == 0)
            {
                choose(picker, k, false);
                break;
            }
        }
    }
}

} // namespace

namespace
{

bool handleSlotError(Game * game, Input input, Picker * picker, int key)
{
    if (game->screen == Screen::SaveSlotError)
    {
        const bool hit = inside(game->answers.front().rect, game->x, game->y);

        if ((input.type == EventType::Down) && hit)
        {
            game->pressed = game->answers.front().command;
        }

        if ((key == key_code::enter) || (key == key_code::escape) ||
            ((input.type == EventType::Up) && hit && (game->pressed != 0)))
        {
            game->screen = picker->saving ? Screen::SaveSlot : Screen::LoadSlot;
            picker->selected = picker->caret = picker->editing;
        }

        if (input.type == EventType::Up)
        {
            game->pressed = 0;
        }

        return true;
    }

    return false;
}

void selectSlotRow(Game * game, Picker * picker)
{
    if (inside(picker->list, game->x, game->y))
    {
        picker->editing = false;
        if (game->x >= picker->list.x + picker->list.w - picker_layout::scrollWidth)
        {
            scroll_bar::press(*game,
                              scroll_bar::listBar(picker->list),
                              picker->index,
                              picker->count,
                              picker->list.h / picker_id::row,
                              [](Game & owner, int row) { choose(&owner.picker, row, true); });
            return;
        }

        choose(picker, picker->first + ((game->y - picker->list.y) / picker_id::row), true);
    }
    else if (inside(picker->edit, game->x, game->y))
    {
        picker->selected = picker->editing = true;
        picker->cursor = static_cast<int>(strlen(picker->title.data()));
    }
}

void clickSlotButton(Game * game, int id)
{
    if (id == picker_id::cancel)
    {
        closePicker(game);
    }
    else
    {
        submit(game);
    }
}

} // namespace

void pickerInput(Game * game, Input input)
{
    Picker * picker = &game->picker;
    const int fallback = input.type == EventType::Quit ? key_code::escape : 0;
    const int key = input.type == EventType::Key ? input.key : fallback;

    if (key == 0)
    {
        game->x = input.x;
        game->y = input.y;
    }

    if (handleSlotError(game, input, picker, key))
    {
        return;
    }

    if (key == key_code::escape)
    {
        closePicker(game);
    }
    else if (key == key_code::enter)
    {
        submit(game);
    }
    else if ((key == key_code::keyUp) || (key == key_code::keyDown))
    {
        picker->editing = false;
        choose(picker, picker->index + (key == key_code::keyDown ? 1 : -1), true);
    }
    else if (key == key_code::tab)
    {
        picker->editing = !picker->editing;
        picker->selected = picker->editing;
    }
    else if (key != 0)
    {
        edit(picker, key);
    }
    else if (input.type == EventType::Down)
    {
        game->pressed = buttonAt(picker->buttons.data(), 2, game->x, game->y);

        selectSlotRow(game, picker);
    }
    else if (input.type == EventType::Up)
    {
        const int id = buttonAt(picker->buttons.data(), 2, game->x, game->y);

        if ((id != 0) && (id == game->pressed))
        {
            clickSlotButton(game, id);
        }

        game->pressed = 0;
    }
}
