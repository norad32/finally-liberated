#include "fl/core/options.hpp"
#include "battle_view/view.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/music.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>

namespace option_kind
{

constexpr int textControl = 1;
constexpr int iconControl = 2;
constexpr int sliderControl = 5;
constexpr int bitmapControl = 7;
constexpr int controlCount = 17;

} // namespace option_kind

namespace options_id
{

constexpr int back = 102;
constexpr int autosave = 220;
constexpr int musicControl = 229;
constexpr int effects = musicControl + 1;
constexpr int voices = effects + 1;
constexpr int grid = voices + 1;
constexpr int videoControl = grid + 1;
constexpr int watch = videoControl + 1;
constexpr int load = 2098;
constexpr int exit = 2102;
constexpr int save = 2105;

} // namespace options_id

namespace
{

bool readLabel(Reader * reader, std::span<char> text)
{
    const unsigned n = word(reader);
    const uint8_t * p = take(reader, n);

    if ((p == nullptr) || (n >= text.size()))
    {
        return false;
    }

    memcpy(text.data(), p, n);
    storage::at(text, n) = 0;
    return true;
}

constexpr int maxVolume = 127;
constexpr int minimumPanel = 32;
bool readControl(OptionControl * c, const char * root, Reader * reader)
{
    c->type = binary::signedDword(reader);
    c->id = binary::signedDword(reader);
    c->rect.x = binary::signedDword(reader);
    c->rect.y = binary::signedDword(reader);
    c->rect.w = binary::signedDword(reader);
    c->rect.h = binary::signedDword(reader);

    if ((static_cast<unsigned>(c->rect.w) > canvas::width) || (static_cast<unsigned>(c->rect.h) > canvas::height) ||
        (static_cast<unsigned>(c->rect.x) > static_cast<unsigned>(canvas::width - c->rect.w)) ||
        (static_cast<unsigned>(c->rect.y) > static_cast<unsigned>(canvas::height - c->rect.h)))
    {
        return false;
    }

    dword(reader);
    c->ink = binary::signedDword(reader);
    c->paper = binary::signedDword(reader);
    word(reader);

    if (c->type == option_kind::sliderControl)
    {
        c->count = binary::signedDword(reader);
        c->page = binary::signedDword(reader);

        if ((c->id < options_id::musicControl) || (c->id > options_id::voices) || (c->count != maxVolume + 1) ||
            (c->rect.h <= scroll_bar::fixedHeight) || (c->page < 1) || (c->page >= c->count))
        {
            return false;
        }
    }
    else if (c->type == option_kind::textControl)
    {
        for (int j = 0; j < 2; j++)
        {
            if (!readLabel(reader, c->label.at(j)))
            {
                return false;
            }
        }
    }
    else if ((c->type == option_kind::iconControl) || (c->type == option_kind::bitmapControl))
    {
        std::array<char, game_limits::messageBytes> path{};

        if (!readLabel(reader, path) || !imageLoad(root, path.data(), &c->art, false) || (c->art.width != c->rect.w) ||
            (c->art.height != c->rect.h))
        {
            return false;
        }
    }
    else
    {
        return false;
    }

    return !reader->failed;
}

bool loadOptions(OptionsScreen * optionsScreen, const char * root, Reader reader)
{
    Rect * rect = &optionsScreen->bounds;
    rect->x = word(&reader);
    rect->y = word(&reader);
    rect->w = word(&reader);
    rect->h = word(&reader);
    word(&reader);

    if ((rect->w < minimumPanel) || (rect->h < minimumPanel) || (rect->x + rect->w > canvas::width) ||
        (rect->y + rect->h > canvas::height) || (word(&reader) != option_kind::controlCount))
    {
        return false;
    }

    fitPanel(rect);

    for (int i = 0; i < option_kind::controlCount; i++)
    {
        OptionControl * c = &optionsScreen->controls.at(i);

        if (!readControl(c, root, &reader))
        {
            return false;
        }
    }

    return !reader.failed;
}

} // namespace

void freeOptions(OptionsScreen * optionsScreen)
{
    for (int i = 0; i < option_kind::controlCount; i++)
    {
        optionsScreen->controls.at(i).art = {};
    }

    *optionsScreen = OptionsScreen{};
}

void openOptions(Game * game)
{
    OptionsScreen * optionsScreen = &game->session.battleView->optionsScreen;
    Asset file;

    if (!readAsset(game->root, "spmarine.res", &file))
    {
        return;
    }

    const bool ok = loadOptions(optionsScreen, game->root, resource(file.asFile(), "Options"));
    file = {};

    if (!ok)
    {
        freeOptions(optionsScreen);
        strcpy(game->notice.data(), "Cannot load Options.");
        return;
    }

    game->screen = Screen::Options;
    game->pressed = 0;
    optionsScreen->focus = options_id::musicControl;
}

void bevel(Surface * surface, Rect rect, int n, bool raised)
{
    const int left = rect.x - n;
    const int top = rect.y - n;
    const int w = rect.w + (2 * n);
    const int h = rect.h + (2 * n);
    const int light = raised ? 0x5248 : 0x3da6;
    const int dark = raised ? 0x3da6 : 0x5248;
    fill(surface, Rect{.x = left, .y = top, .w = w, .h = 1}, light);
    fill(surface, Rect{.x = left, .y = top, .w = 1, .h = h}, light);
    fill(surface, Rect{.x = left, .y = top + h - 1, .w = w, .h = 1}, dark);
    fill(surface, Rect{.x = left + w - 1, .y = top, .w = 1, .h = h}, dark);
    fill(surface, Rect{.x = left + w - 1, .y = top, .w = 1, .h = 1}, palette::bevelCorner);
    fill(surface, Rect{.x = left, .y = top + h - 1, .w = 1, .h = 1}, palette::bevelCorner);
}

namespace
{

int * value(Options * options, int id)
{
    switch (id)
    {
        case options_id::musicControl:
            return &options->music;

        case options_id::effects:
            return &options->effects;

        case options_id::voices:
            return &options->voices;

        case options_id::grid:
            return &options->grid;

        case options_id::videoControl:
            return &options->cinematics;

        case options_id::watch:
            return &options->watch_ai;

        case options_id::autosave:
            return &options->autosave;

        default:
            return nullptr;
    }
}

int thumb(const OptionControl * c, int level)
{
    return scroll_bar::side + ((c->rect.h - scroll_bar::fixedHeight) * (maxVolume - level) / (c->count - 1));
}

} // namespace

void drawOptions(Game * game)
{
    const OptionsScreen * optionsScreen = &game->session.battleView->optionsScreen;
    Surface * surface = &game->surface;
    drawPanel(game, optionsScreen->bounds);

    for (int i = 0; i < option_kind::controlCount; i++)
    {
        const OptionControl * c = &optionsScreen->controls.at(i);
        const Rect rect = c->rect;
        const bool focus = c->id == optionsScreen->focus;
        const bool pressed = c->id == game->pressed;
        const int * v = value(&game->options, c->id);

        if (c->type == option_kind::sliderControl)
        {
            const Image * bar = &game->session.view.scroll;
            bevel(surface, rect, 1, focus);
            fill(surface, rect, c->paper);
            blit(surface, bar, static_cast<int>(focus), rect.x, rect.y, false);
            blit(surface,
                 bar,
                 scroll_bar::bottomFrame + static_cast<int>(focus),
                 rect.x,
                 rect.y + rect.h - scroll_bar::side,
                 false);
            blit(surface,
                 bar,
                 scroll_bar::thumbFrame + (optionsScreen->dragging == c->id ? 2 : static_cast<int>(focus)),
                 rect.x,
                 rect.y + thumb(c, *v),
                 false);
        }
        else if (c->type == option_kind::textControl)
        {
            bevel(surface, rect, 1, !pressed);
            bevel(surface, rect, 2, focus != pressed);
            fill(surface, rect, c->paper);
            std::array<char, sizeof c->label.front()> label{};
            strcpy(label.data(), c->label.at(static_cast<size_t>((v != nullptr) && ((*v) != 0))).data());
            char * key = strchr(label.data(), '~');

            if (key != nullptr)
            {
                const auto tail = std::span{label}.subspan(static_cast<size_t>(key - label.data()) + 1);
                memmove(key, tail.data(), strlen(key));
            }

            paintText(surface,
                      game->font.asFile(),
                      label.data(),
                      rect.x + (rect.w / 2) - (textWidth(game->font.asFile(), label.data()) / 2),
                      rect.y + (rect.h / 2) - (art::fontHeight(game->font) / 2),
                      c->ink);
        }
        else
        {
            const int frame = pressed ? 2 : static_cast<int>(focus) + ((v != nullptr) && ((*v) == 0) ? 3 : 0);
            blit(surface, &c->art, frame, rect.x, rect.y, true);
        }
    }
}

namespace
{

void adjust(Game * game, const OptionControl * c, int y, bool drag)
{
    int * level = value(&game->options, c->id);
    const int position = y - c->rect.y;
    const int at = thumb(c, *level);

    if (drag || ((position >= at) && (position < at + scroll_bar::side)))
    {
        game->session.battleView->optionsScreen.dragging = c->id;
        *level = maxVolume - (c->count * (position - (scroll_bar::fixedHeight / 2)) / (c->rect.h - scroll_bar::fixedHeight));
    }
    else if (position < scroll_bar::side)
    {
        (*level)++;
    }
    else if (position >= c->rect.h - scroll_bar::side)
    {
        (*level)--;
    }
    else
    {
        *level += position < at ? c->page : -c->page;
    }

    *level = std::max(*level, 0);

    *level = std::min(*level, maxVolume);

    if (c->id == options_id::musicControl)
    {
        // Muting changes the gain; the stream and playlist clock continue.
        audio::setMusicLevel(*game, *level);
    }
}

void activate(Game * game, int id)
{
    clickSound(game);

    if ((id == options_id::back) || (id == options_id::exit))
    {
        const bool saved = writeOptions(game->ini, &game->options);
        freeOptions(&game->session.battleView->optionsScreen);
        game->screen = Screen::Battle;
        /* Let the normal map hover timer refresh the cursor and hint.
           Closing a modal dialog is not an immediate tile inspection. */
        handleInput(game, Input{.type = EventType::Move, .key = 0, .x = game->x, .y = game->y});

        if (!saved)
        {
            battle_view::showError(game, "Could not save the options.");
            if (game->screen == Screen::Disabled)
            {
                game->session.battleView->leaveAfterError = id == options_id::exit;
                return;
            }
        }

        if (id == options_id::exit)
        {
            battleInput(game, Input{.type = EventType::Key, .key = key_code::backspace, .x = 0, .y = 0});
        }
    }
    else if ((id == options_id::load) || (id == options_id::save))
    {
        openPicker(game, id == options_id::save);
    }
    else
    {
        int * v = value(&game->options, id);

        if ((v != nullptr) && ((id < options_id::musicControl) || (id > options_id::voices)))
        {
            *v = static_cast<int>((*v) == 0);
        }

        if (id == options_id::grid)
        {
            game->session.battleView->repaint = true;
        }
    }
}

void handleShortcut(Game * game, Input input)
{
    if ((input.type == EventType::Quit) || (input.key == 'x'))
    {
        activate(game, options_id::exit);
    }
    else if (input.key == key_code::escape)
    {
        activate(game, options_id::back);
    }
    else if (input.key == 's')
    {
        activate(game, options_id::save);
    }
    else if (input.key == 'l')
    {
        activate(game, options_id::load);
    }
    else if (input.key == key_code::enter)
    {
        activate(game, game->session.battleView->optionsScreen.focus);
    }
}

} // namespace

void optionsInput(Game * game, Input input)
{
    OptionsScreen * optionsScreen = &game->session.battleView->optionsScreen;

    if ((input.type == EventType::Quit) || (input.type == EventType::Key))
    {
        handleShortcut(game, input);
        return;
    }

    game->x = input.x;
    game->y = input.y;
    int hit = 0;

    for (int i = 0; i < option_kind::controlCount; i++)
    {
        const OptionControl * c = &optionsScreen->controls.at(i);
        const Rect rect = c->rect;

        if (optionsScreen->dragging != 0)
        {
            if ((optionsScreen->dragging == c->id) && (input.type == EventType::Move))
            {
                adjust(game, c, game->y, true);
            }
        }
        else if ((c->type != option_kind::iconControl) && (game->x >= rect.x) && (game->x < rect.x + rect.w) &&
                 (game->y >= rect.y) && (game->y < rect.y + rect.h))
        {
            hit = optionsScreen->focus = c->id;

            if ((input.type == EventType::Down) && (c->type == option_kind::sliderControl))
            {
                adjust(game, c, game->y, false);
            }
        }
    }

    if (input.type == EventType::Down)
    {
        game->pressed = hit;
    }

    if (input.type == EventType::Up)
    {
        optionsScreen->dragging = 0;

        if ((hit != 0) && (hit == game->pressed))
        {
            activate(game, hit);
        }

        game->pressed = 0;
    }
}
