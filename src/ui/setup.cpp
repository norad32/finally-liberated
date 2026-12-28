#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/text_rows.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace setup_layout
{

constexpr int buttonType = 7;
constexpr int sliderType = 5;
constexpr int sliderFrames = 1501;
constexpr int sliderPage = 100;
constexpr int sliderMargins = 48;
constexpr int listType = 6;
constexpr int listMinWidth = 36;
constexpr int listMinHeight = 50;
constexpr int minimumWidth = 32;
constexpr int encodedRows = 20000;
constexpr int lineHeight = 13;
constexpr int singleRow = 20001;
constexpr int thumbWidth = 16;
constexpr int formatBytes = 32;
constexpr int defaultResourcePoints = 1000;
constexpr int campaignDifficulty = 75;
constexpr int browseMs = 5000;
constexpr int updateMs = 500;
constexpr int openingScenario = 0x1200;
constexpr int nameFormat = 613;
constexpr int maxFormatLength = 13;
constexpr unsigned lowShift = 8U;
constexpr unsigned highShift = 12U;
constexpr unsigned scenarioMask = 15U;
constexpr int descriptionBytes = 160;
constexpr int firstDescription = 299;
constexpr int scenarioShift = 12;
constexpr int choices = 8;
constexpr int sliderInset = 17;
constexpr int sliderEnds = 33;
constexpr int leftAction = 12;
constexpr int labelBytes = 48;
constexpr int armyTypeMessage = 603;
constexpr int armyTypeX = 336;
constexpr int armyTypeY = 24;
constexpr int playerPitch = 64;
constexpr int controlMessage = 604;
constexpr int controlX = 499;
constexpr int controlY = 21;
constexpr int hintX = 130;
constexpr int hintY = 450;
constexpr int hintWidth = 385;
constexpr int pointStep = 5;
constexpr int minResourcePoints = 500;
constexpr int maxResourcePoints = 8000;
constexpr int steps = (maxResourcePoints - minResourcePoints) / pointStep;
constexpr int controlStride = 10;

} // namespace setup_layout

namespace setup_id
{

constexpr int accept = 102;
constexpr int back = accept + 1;
constexpr int cancel = 105;
constexpr int help = 221;
constexpr int armyType = 500;
constexpr int controlButton = 510;
constexpr int nameControl = 520;
constexpr int resourcePointsControl = 530;
constexpr int sliderControl = 540;
constexpr int radioControl = 800;
constexpr int pictureControl = 810;
constexpr int detachmentMode = 850;
constexpr int network = 900;
constexpr int descriptionControl = 910;
constexpr int difficulty = 4001;
constexpr int mode = difficulty + 1;

} // namespace setup_id

namespace
{

bool readName(Reader * reader, std::span<char> destination)
{
    const size_t n = word(reader);
    const uint8_t * text = take(reader, n);

    if ((text == nullptr) || (n >= destination.size()))
    {
        return false;
    }

    memcpy(destination.data(), text, n);
    storage::at(destination, n) = 0;
    return true;
}

} // namespace

namespace
{

bool readControlDetails(Reader & reader, const char * root, OptionControl * c, const Rect * p, unsigned flags)
{
    switch (c->type)
    {
        case 1:
            if (word(&reader) != 0)
            {
                return false;
            }

            if (word(&reader) != 0)
            {
                return false;
            }

            break;

        case 2:
        case setup_layout::buttonType:
            if (!readName(&reader, c->label.front()))
            {
                return false;
            }

            if ((c->type == setup_layout::buttonType) || ((flags & 1U) != 0U))
            {
                Bitmap * art = &c->art;

                if (!imageLoad(root, c->label.front().data(), art, false) || (art->width != p->w) || (art->height != p->h))
                {
                    return false;
                }
            }

            break;

        case 4:
            c->count = binary::signedDword(&reader);
            break;

        case setup_layout::sliderType:
            c->count = binary::signedDword(&reader);
            c->page = binary::signedDword(&reader);

            if ((c->count != setup_layout::sliderFrames) || (c->page != setup_layout::sliderPage) ||
                (p->w <= setup_layout::sliderMargins))
            {
                return false;
            }

            break;

        case setup_layout::listType:
            if ((p->w < setup_layout::listMinWidth) || (p->h < setup_layout::listMinHeight))
            {
                return false;
            }

            break;

        default:
            return false;
    }

    return true;
}

} // namespace

/* Variable trailing fields depend on the control class. 20001 denotes one text row;
   horizontal sliders instead use the arrow height. */
bool readControls(OptionControl * controls, Rect * rect, const char * root, Reader reader, int count)
{
    rect->x = word(&reader);
    rect->y = word(&reader);
    rect->w = word(&reader);
    rect->h = word(&reader);
    word(&reader);

    if ((rect->w < setup_layout::minimumWidth) || (rect->h < setup_layout::minimumWidth) ||
        (rect->x + rect->w > canvas::width) || (rect->y + rect->h > canvas::height) || std::cmp_not_equal(word(&reader), count))
    {
        return false;
    }

    for (int i = 0; i < count; i++)
    {
        OptionControl * c = &storage::at(std::span{controls, static_cast<size_t>(count)}, i);
        Rect * p = &c->rect;
        c->type = binary::signedDword(&reader);
        c->id = binary::signedDword(&reader);
        p->x = binary::signedDword(&reader);
        p->y = binary::signedDword(&reader);
        p->w = binary::signedDword(&reader);
        p->h = binary::signedDword(&reader);
        const unsigned flags = dword(&reader);
        c->ink = binary::signedDword(&reader);
        c->paper = binary::signedDword(&reader);

        if (word(&reader) != 0U)
        {
            return false;
        }

        if ((c->type == setup_layout::listType) && (p->h > setup_layout::encodedRows) &&
            (p->h <= setup_layout::encodedRows + (canvas::height / setup_layout::lineHeight)))
        {
            p->h = (p->h - setup_layout::encodedRows) * setup_layout::lineHeight;
        }
        else if (p->h == setup_layout::singleRow)
        {
            p->h = c->type == setup_layout::sliderType ? setup_layout::thumbWidth : setup_layout::lineHeight;
        }

        if ((p->w < 1) || (p->w > canvas::width) || (p->h < 1) || (p->h > canvas::height) ||
            (static_cast<unsigned>(p->x) > static_cast<unsigned>(canvas::width - p->w)) ||
            (static_cast<unsigned>(p->y) > static_cast<unsigned>(canvas::height - p->h)))
        {
            return false;
        }

        if (!readControlDetails(reader, root, c, p, flags))
        {
            return false;
        }
    }

    return !reader.failed && (reader.left == 0U);
}

void freeControls(OptionControl * controls, int count)
{
    for (auto & control : std::span{controls, static_cast<size_t>(count)})
    {
        control.art = {};
    }
}

void freeSetup(Setup * setup)
{
    *setup = Setup{};
}

void closeSetup(Game * game)
{
    const Screen parent = game->setup.parent;

    if (parent != Screen::Menu)
    {
        auto & session = game->session;
        if (game->setup.borrowedCache)
        {
            session.view.pages = std::move(game->setup.parentPages);
            session.view.sheets = std::move(game->setup.parentSheets);
        }

        freeSetup(&game->setup);
        game->pressed = 0;
        game->screen = parent;

        if (parent == Screen::Battle)
        {
            session.battleView->repaint = true;
            session.battleView->picked = false;
            showRange(*game);
        }

        return;
    }

    closeCompanyScreenCodex(game);
    const bool deployed = game->quickBattleSetup && (game->session.count != 0);
    closeQuickBattle(game);
    freePages(&game->session);
    freeSetup(&game->setup);

    if (deployed)
    {
        endSession(game);
    }

    game->pressed = game->focus = 0;
    game->hover = -2;
    game->screen = Screen::Menu;
}

namespace
{

void focusCampaign(const Game * game, Setup * d)
{
    for (int i = 0; i < d->count; i++)
    {
        const OptionControl * c = &d->controls.at(i);
        const Rect rect = c->rect;

        if ((c->type == setup_layout::buttonType) && (game->x >= rect.x) && (game->x < rect.x + rect.w) &&
            (game->y >= rect.y) && (game->y < rect.y + rect.h))
        {
            d->focus = c->id;
        }
    }
}

void initialisePlayers(Setup * d, std::array<char, setup_layout::formatBytes> & format, const char * number)
{
    for (int i = 0; i < 4; i++)
    {
        d->armyType.at(i) = i < 2 ? i : 2;
        d->computer.at(i) = static_cast<int>(i != 0);
        d->resourcePoints.at(i) = setup_layout::defaultResourcePoints;
        text::write(d->armyLeaders.at(i), "%.*s%d", static_cast<int>(number - format.data()), format.data(), i + 1);
    }
}

} // namespace

namespace
{

bool prepareQuickBattle(Game * game, Setup * d)
{
    if (!loadSessionRegions(game))
    {
        return false;
    }

    Asset resourceFile;

    if (!readAsset(game->root, "spmarine.res", &resourceFile))
    {
        return false;
    }

    const bool ok = message(
        resource(resourceFile.asFile(), "PreGenStr"), 1038, game->session.regiment.data(), sizeof game->session.regiment);
    resourceFile = {};

    if (!ok)
    {
        return false;
    }

    /* Both timers run even without a network session. */
    game->timers.schedule(d->browse, d, setup_layout::browseMs, game->now);
    game->timers.schedule(d->update, d, setup_layout::updateMs, game->now);
    game->session.resourcePoints = setup_layout::defaultResourcePoints;
    game->session.difficulty = board::percent;
    game->session.armyType = army_type::imperial;
    game->session.flags = 2;
    game->playMode = 0;
    d->scenario = setup_layout::openingScenario;
    d->focus = setup_id::network;
    std::array<char, setup_layout::formatBytes> format{};

    if (!message(d->strings, setup_layout::nameFormat, format.data(), sizeof format))
    {
        return false;
    }

    const char * number = strstr(format.data(), "%d");

    if ((number == nullptr) || (number - format.data() > setup_layout::maxFormatLength) ||
        (format.at(static_cast<size_t>(number - format.data()) + 2) != 0))
    {
        return false;
    }

    initialisePlayers(d, format, number);

    return true;
}

} // namespace

void codex::openFromMap(Game & game, const UnitType * unit)
{
    // The preview replaces its sprite cache on every page change. Keep
    // the original list nodes alive for the deployed units' art pointers.
    game.setup.parent = game.screen;
    game.setup.borrowedCache = true;
    game.setup.codexUnit = unit;
    game.setup.parentPages = std::move(game.session.view.pages);
    game.setup.parentSheets = std::move(game.session.view.sheets);
    game.pressed = 0;
    openSetup(&game, Screen::Codex);
}

namespace
{

void configureCampaign(Game * game, Setup * setup)
{
    fitPanel(&setup->bounds);

    if (setup->parent == Screen::Menu)
    {
        game->session.difficulty = setup_layout::campaignDifficulty;
        game->playMode = 0;
    }

    const int level = game->session.difficulty;
    setup->difficulty = static_cast<int>(level >= board::percent) + static_cast<int>(level > board::percent);
    setup->focus = setup_id::difficulty;
    focusCampaign(game, setup);
}

} // namespace

void openSetup(Game * game, Screen screen)
{
    Setup * d = &game->setup;
    const bool quickBattle = screen == Screen::QuickBattle;
    const bool campaign = screen == Screen::Campaign;
    Reader reader{};

    struct Dialog
    {
        const char * strings;
        const char * controls;
        int count;
    };
    constexpr Dialog quickBattleDialog{.strings = "NetStr", .controls = "Quick", .count = 42};
    constexpr Dialog strategic{.strings = "CampOptStr", .controls = "CampOptions", .count = 8};
    constexpr Dialog encyclopedia{.strings = "EncycStr", .controls = "UnitEncyc", .count = 14};
    const auto other = campaign ? strategic : encyclopedia;
    const auto dialog = quickBattle ? quickBattleDialog : other;

    if (!readAsset(game->root, quickBattle ? "dplay.res" : "spmarine.res", &d->resourceFile))
    {
        goto fail;
    }

    d->strings = resource(d->resourceFile.asFile(), dialog.strings);
    reader = resource(d->resourceFile.asFile(), dialog.controls);
    d->count = dialog.count;

    if (d->strings.failed || !readControls(d->controls.data(), &d->bounds, game->root, reader, d->count))
    {
        goto fail;
    }

    if (campaign)
    {
        configureCampaign(game, d);
    }
    else
    {
        if (!imageLoad(game->root, quickBattle ? "tga/g_setup.tga" : "tga/ip1.tga", &d->background, true) ||
            !imageLoad(game->root, "bin/scroll.img", &d->scroll, false))
        {
            goto fail;
        }

        if (quickBattle)
        {
            if (!prepareQuickBattle(game, d))
            {
                goto fail;
            }
        }
        else if (!openCodex(game))
        {
            goto fail;
        }
    }

    game->screen = screen;
    return;
fail:
    if (closeCompanyScreenCodex(game))
    {
        return;
    }

    closeSetup(game);
    strcpy(game->notice.data(), "Cannot load setup resources.");
    game->hover = -1;
}

namespace
{

int wrap(const Game * game, std::span<char> text, std::array<char *, 4> & lines, int width)
{
    size_t row = 0;
    size_t start = 0;

    while ((row < lines.size()) && (storage::at(text, start) != 0))
    {
        char * line = &storage::at(text, start);
        lines.at(row++) = line;
        size_t last = text.size();

        while (storage::at(text, start) != 0)
        {
            const bool space = storage::at(text, start) == ' ';

            auto & next = storage::at(text, start + 1);
            const char ch = next;
            next = 0;
            const int w = textWidth(game->font.asFile(), line);
            next = ch;

            if ((w > width) && (last != text.size()))
            {
                storage::at(text, last) = 0;
                start = last + 1;
                break;
            }

            if (space)
            {
                last = start;
            }

            start++;
        }
    }

    return static_cast<int>(row);
}

void drawCampaign(Game * game)
{
    Setup * setup = &game->setup;
    Surface * surface = &game->surface;
    framePanel(game, setup->bounds, &game->panel);

    for (int i = 0; i < setup->count; i++)
    {
        const OptionControl * c = &setup->controls.at(i);
        const Rect rect = c->rect;

        if (c->type == 2)
        {
            int x = rect.x;

            if (i == 0)
            {
                x += (rect.w / 2) - (textWidth(game->font.asFile(), c->label.front().data()) / 2);
            }

            paintText(surface,
                      game->font.asFile(),
                      c->label.front().data(),
                      x,
                      rect.y + ((rect.h - art::fontHeight(game->font)) / 2),
                      c->ink);
        }
        else if (c->id == setup_id::help)
        {
            bevel(surface, rect, 1, true);
            bevel(surface, rect, 2, false);
            fill(surface, rect, c->paper);
            std::array<char, sizeof setup->hint> text{};
            std::array<char *, 4> lines{};
            strcpy(text.data(), setup->hint.data());
            /* Reserve a wide caret cell even in help fields. */
            const int n = wrap(game, text, lines, rect.w - textWidth(game->font.asFile(), "W"));
            const int h = art::fontHeight(game->font);

            for (int j = 0; (j < n) && ((j + 1) * h <= rect.h); j++)
            {
                paintText(surface, game->font.asFile(), lines.at(j), rect.x, rect.y + (j * h), c->ink);
            }
        }
        else
        {
            int frame = game->pressed == c->id ? 2 : static_cast<int>(setup->focus == c->id);

            if (c->id == setup_id::difficulty)
            {
                frame += 3 * setup->difficulty;
            }

            if ((c->id == setup_id::mode) && (game->playMode != 0))
            {
                frame += 3;
            }

            blit(surface, &c->art, frame, rect.x, rect.y, true);
        }
    }
}

bool scenarioChoice(const Setup * setup, int n)
{
    return binary::masked(binary::floorShift(setup->scenario, n < 4 ? setup_layout::lowShift : setup_layout::highShift),
                          setup_layout::scenarioMask) == binary::masked(n, 3U) + 1;
}

void description(Game * game, Rect rect)
{
    std::array<char, setup_layout::descriptionBytes> text{};
    const Setup * setup = &game->setup;

    if (!message(setup->strings,
                 setup_layout::firstDescription + binary::floorShift(setup->scenario, setup_layout::scenarioShift),
                 text.data(),
                 sizeof text))
    {
        return;
    }

    int count = 0;

    if (!forEachTextRow(game->font.asFile(), text.data(), rect.w, [&count](const char *) { count++; }))
    {
        return;
    }

    const int h = art::fontHeight(game->font);
    int y = rect.y + ((rect.h - (count * h)) / 2);
    fill(&game->surface, rect, palette::paper);
    const auto paint = [&](const char * row)
    {
        const int x = rect.x + (rect.w / 2) - (textWidth(game->font.asFile(), row) / 2);
        paintText(&game->surface, game->font.asFile(), row, x, y, palette::white);
        y += h;
    };
    forEachTextRow(game->font.asFile(), text.data(), rect.w, paint);
}

void selectQuickBattleFrame(const Game * game, Setup * setup, int id, int row, bool focus, int & frame)
{
    if ((id >= setup_id::armyType) && (id < setup_id::armyType + 4))
    {
        frame += 3 * setup->armyType.at(row);
    }

    if ((id >= setup_id::controlButton) && (id < setup_id::controlButton + 4))
    {
        frame += 3 * (setup->armyType.at(row) == 2 ? 2 : setup->computer.at(row));
    }

    if (((id == setup_id::detachmentMode) && (game->playMode != 0)) ||
        ((id >= setup_id::radioControl) && (id < setup_id::radioControl + setup_layout::choices) &&
         scenarioChoice(setup, id - setup_id::radioControl)))
    {
        frame = 3 + static_cast<int>(focus);
    }
}

void drawSlider(Game & game, const OptionControl * c, int row, const Rect & rect, bool focus, bool enabled)
{
    auto * setup = &game.setup;
    auto * surface = &game.surface;
    const int x = rect.x + 16 + ((rect.w - 48) * (setup->resourcePoints.at(row) - 500) / 7500);
    bevel(surface, rect, 1, focus);
    fill(surface,
         Rect{.x = rect.x + setup_layout::sliderInset, .y = rect.y, .w = rect.w - setup_layout::sliderEnds, .h = rect.h},
         enabled ? c->paper : palette::disabled(c->paper));
    blit(surface, &setup->scroll, setup_layout::leftAction + (enabled ? static_cast<int>(focus) : 3), rect.x, rect.y, false);
    blit(surface,
         &setup->scroll,
         4 + (enabled ? static_cast<int>(focus) : 3),
         rect.x + rect.w - setup_layout::thumbWidth,
         rect.y,
         false);
    const int frame = game.scrollHold.dragging(rect) ? 2 : static_cast<int>(focus);
    blit(surface, &setup->scroll, scroll_bar::thumbFrame + (enabled ? frame : 3), x, rect.y, false);
}

void drawQuickBattle(Game * game)
{
    Setup * setup = &game->setup;
    Surface * surface = &game->surface;
    std::array<char, setup_layout::labelBytes> label{};

    for (int i = 0; i < 4; i++)
    {
        if (message(setup->strings, setup_layout::armyTypeMessage, label.data(), sizeof label))
        {
            paintText(surface,
                      game->font.asFile(),
                      label.data(),
                      setup_layout::armyTypeX,
                      setup_layout::armyTypeY + (setup_layout::playerPitch * i),
                      palette::light);
        }

        if (message(setup->strings, setup_layout::controlMessage, label.data(), sizeof label))
        {
            paintText(surface,
                      game->font.asFile(),
                      label.data(),
                      setup_layout::controlX,
                      setup_layout::controlY + (setup_layout::playerPitch * i),
                      palette::light);
        }
    }

    for (int i = 0; i < setup->count; i++)
    {
        const OptionControl * c = &setup->controls.at(i);
        const int id = c->id;
        const int row = id % 10;
        const Rect rect = c->rect;
        const bool focus = setup->focus == id;
        int frame = game->pressed == id ? 2 : static_cast<int>(focus);

        if (id == setup_id::descriptionControl)
        {
            description(game, rect);
        }
        else if ((id >= setup_id::pictureControl) && (id < setup_id::pictureControl + setup_layout::choices))
        {
            blit(surface,
                 &c->art,
                 static_cast<int>(scenarioChoice(setup, id - setup_id::pictureControl)),
                 rect.x,
                 rect.y,
                 false);
        }
        else if (c->type == setup_layout::buttonType)
        {
            selectQuickBattleFrame(game, setup, id, row, focus, frame);

            blit(surface, &c->art, frame, rect.x, rect.y, true);
        }
        else if ((id >= setup_id::nameControl) && (id <= setup_id::sliderControl + 3) && (row < 4))
        {
            const bool enabled = setup->armyType.at(row) != 2;
            const int ink = enabled ? c->ink : palette::disabled(c->ink);

            if (id >= setup_id::sliderControl)
            {
                drawSlider(*game, c, row, rect, focus, enabled);
            }
            else if (id >= setup_id::resourcePointsControl)
            {
                text::write(label, "%d", setup->resourcePoints.at(row));
                fill(surface, rect, c->paper);
                paintText(surface,
                          game->font.asFile(),
                          label.data(),
                          rect.x + rect.w - 1 - textWidth(game->font.asFile(), label.data()),
                          rect.y,
                          c->ink);
            }
            else
            {
                fill(surface, rect, c->paper);
                paintText(surface, game->font.asFile(), setup->armyLeaders.at(row).data(), rect.x, rect.y, ink);
            }
        }
    }

    if ((*setup->hint.data()) != 0)
    {
        fill(surface,
             Rect{
                 .x = setup_layout::hintX,
                 .y = setup_layout::hintY,
                 .w = setup_layout::hintWidth,
                 .h = art::fontHeight(game->font),
             },
             palette::paper);
        paintText(surface, game->font.asFile(), setup->hint.data(), setup_layout::hintX, setup_layout::hintY, palette::light);
    }
}

} // namespace

void drawSetup(Game * game)
{
    if (game->screen == Screen::Campaign)
    {
        drawCampaign(game);
    }
    else
    {
        blit(&game->surface, &game->setup.background, 0, 0, 0, false);

        if (game->screen == Screen::QuickBattle)
        {
            drawQuickBattle(game);
        }
        else
        {
            drawCodex(game);
        }
    }
}

namespace
{

void cycleArmyType(Setup * setup, int id)
{
    const int i = id - setup_id::armyType;
    setup->armyType.at(i) = (setup->armyType.at(i) + 1) % (i < 2 ? 2 : 3);

    if (i < 2)
    {
        setup->armyType.at(binary::toggleLowBit(i)) = binary::toggleLowBit(setup->armyType.at(i));
    }
}

void selectResourcePoints(Game & game, int index)
{
    const int row = game.setup.focus - setup_id::sliderControl;
    game.setup.resourcePoints.at(row) = setup_layout::minResourcePoints + (setup_layout::pointStep * index);
}

void pressSetupScroll(Game & game, const OptionControl & control)
{
    auto & setup = game.setup;
    const int row = control.id - setup_id::sliderControl;

    if ((game.screen == Screen::QuickBattle) && (row >= 0) && (row < 4) && (setup.armyType.at(row) != 2))
    {
        const int index = (setup.resourcePoints.at(row) - setup_layout::minResourcePoints) / setup_layout::pointStep;
        scroll_bar::press(game, control.rect, index, setup_layout::steps + 1, control.page, selectResourcePoints);
    }
    else if ((game.screen == Screen::Codex) && (control.type == setup_layout::listType) &&
             (game.x >= scroll_bar::listBar(control.rect).x - 1))
    {
        setup.focus = control.id;
        game.pressed = 0;
        scroll_bar::press(game, scroll_bar::listBar(control.rect), setup.index, setup.total, 4, selectCodexIndex);
    }
}

void acceptCampaign(Game * game)
{
    closeSetup(game);

    if ((game->screen != Screen::StrategicMap) && !beginCampaign(game))
    {
        endSession(game);
        game->hover = -1;
        strcpy(game->notice.data(), "Cannot load campaign data.");
    }
}

bool hasHuman(const Setup & setup)
{
    constexpr int empty = 2;

    for (size_t i = 0; i < setup.armyType.size(); i++)
    {
        if ((setup.armyType.at(i) != empty) && (setup.computer.at(i) == 0))
        {
            return true;
        }
    }

    return false;
}

void chooseBattleOption(Game * game, Setup * setup, int id)
{
    if ((id >= setup_id::armyType) && (id < setup_id::armyType + 4))
    {
        cycleArmyType(setup, id);
    }
    else if ((id >= setup_id::controlButton) && (id < setup_id::controlButton + 4))
    {
        if (setup->armyType.at(id - setup_id::controlButton) != 2)
        {
            setup->computer.at(id - setup_id::controlButton) =
                binary::toggleLowBit(setup->computer.at(id - setup_id::controlButton));
        }
    }
    else if (((id >= setup_id::radioControl) && (id < setup_id::radioControl + setup_layout::choices)) ||
             ((id >= setup_id::pictureControl) && (id < setup_id::pictureControl + setup_layout::choices)))
    {
        const int n = id % 10;
        const unsigned shift = n < 4 ? 8 : 12;
        const unsigned selected = (static_cast<unsigned>(n) & 3U) + 1;
        setup->scenario = static_cast<int>((static_cast<unsigned>(setup->scenario) & ~(setup_layout::scenarioMask << shift)) |
                                           (selected << shift));
    }
    else if ((id == setup_id::accept) && (game->screen == Screen::QuickBattle))
    {
        if (!hasHuman(*setup))
        {
            strcpy(setup->hint.data(), "Choose at least one human player.");
        }
        else if (!openMaps(game))
        {
            strcpy(setup->hint.data(), "Cannot open map list.");
        }
    }
    else if ((id == setup_id::accept) && (game->screen == Screen::Campaign))
    {
        acceptCampaign(game);
    }
    else if (id == setup_id::network)
    {
        strcpy(setup->hint.data(), "Unavailable in this build.");
    }
}

void choose(Game * game, const OptionControl * c)
{
    clickSound(game);
    Setup * setup = &game->setup;
    const int id = c->id;

    if ((id == setup_id::back) || (id == setup_id::cancel) || ((game->screen == Screen::Codex) && (id == setup_id::accept)))
    {
        if (!closeCompanyScreenCodex(game))
        {
            closeSetup(game);

            if ((id == setup_id::cancel) && (game->screen == Screen::StrategicMap) &&
                layoutPrompt(game, game->session.strategicMap->leave.data()))
            {
                game->screen = Screen::StrategicMapExit;
            }
        }
    }
    else if (game->screen == Screen::Codex)
    {
        codexSelect(game, id);
    }
    else if ((id == setup_id::mode) || (id == setup_id::detachmentMode))
    {
        game->playMode = binary::toggleLowBit(game->playMode);

        if (id == setup_id::detachmentMode)
        {
            message(setup->strings, id + game->playMode, setup->hint.data(), sizeof setup->hint);
        }
    }
    else if (id == setup_id::difficulty)
    {
        static constexpr std::array<int, 3> levels = {{75, 100, 150}};
        setup->difficulty = (setup->difficulty + 1) % 3;
        game->session.difficulty = levels.at(setup->difficulty);
    }
    else
    {
        chooseBattleOption(game, setup, id);
    }
}

} // namespace

namespace
{

void handleSetupCursor(Game * game, Input input, Setup * setup, const OptionControl *& hit)
{
    for (int i = 0; i < setup->count; i++)
    {
        const Rect rect = setup->controls.at(i).rect;

        if ((input.x >= rect.x) && (input.x < rect.x + rect.w) && (input.y >= rect.y) && (input.y < rect.y + rect.h))
        {
            hit = &setup->controls.at(i);
        }
    }

    if (hit != nullptr)
    {
        int id = hit->id;

        if ((game->screen == Screen::QuickBattle) && (input.type == EventType::Down) && (id >= setup_id::nameControl) &&
            (id < setup_id::nameControl + 4) && (setup->armyType.at(id - setup_id::nameControl) != 2))
        {
            setup->focus = id;
            setup->replaceName = true;
        }
        else if ((hit->type == setup_layout::buttonType) || (hit->type == setup_layout::sliderType))
        {
            setup->focus = id;
        }

        if ((id >= setup_id::armyType) && (id < setup_id::sliderControl + 4))
        {
            id -= id % setup_layout::controlStride;
        }

        if ((id >= setup_id::pictureControl) && (id < setup_id::pictureControl + setup_layout::choices))
        {
            id -= setup_id::pictureControl - setup_id::radioControl;
        }

        if ((id >= setup_id::radioControl) && (id < setup_id::radioControl + setup_layout::choices))
        {
            id -= binary::masked((id - setup_id::radioControl), 3U);
        }

        if (id == setup_id::detachmentMode)
        {
            id += game->playMode;
        }

        message(setup->strings, id, setup->hint.data(), sizeof setup->hint);
    }

    if (input.type == EventType::Down)
    {
        game->pressed = (hit != nullptr) ? hit->id : 0;
    }
}

bool editArmyLeader(Game & game, int key)
{
    auto & setup = game.setup;
    const int row = setup.focus - setup_id::nameControl;

    if ((game.screen != Screen::QuickBattle) || (row < 0) || (row >= 4) || (key == key_code::enter))
    {
        return false;
    }

    auto & name = setup.armyLeaders.at(row);
    const size_t length = setup.replaceName ? 0 : strlen(name.data());

    if (key == key_code::backspace)
    {
        name.at(length == 0 ? 0 : length - 1) = 0;
        setup.replaceName = false;
    }
    else if ((key >= ' ') && (key <= '~') && (length + 1 < name.size()))
    {
        name.at(length) = static_cast<char>(key);
        name.at(length + 1) = 0;
        setup.replaceName = false;
    }

    return true;
}

void acceptSetup(Game * game)
{
    const auto & setup = game->setup;

    for (const auto & control : std::span{setup.controls}.first(setup.count))
    {
        if (control.id == setup_id::accept)
        {
            choose(game, &control);
            return;
        }
    }
}

} // namespace

void setupInput(Game * game, Input input)
{
    Setup * setup = &game->setup;

    if ((input.type == EventType::Quit) ||
        ((input.type == EventType::Key) &&
         ((input.key == key_code::escape) || ((game->screen == Screen::Codex) && (input.key == 'd')))))
    {
        if (!closeCompanyScreenCodex(game))
        {
            closeSetup(game);
        }

        return;
    }

    if (input.type == EventType::Key)
    {
        if (editArmyLeader(*game, input.key))
        {
            return;
        }

        if ((game->screen == Screen::Codex) &&
            ((input.key == key_code::keyDown) || (input.key == key_code::keyUp) || (input.key == 'p') || (input.key == 'o') ||
             (input.key == 'i') || (input.key == 'v') || (input.key == 's')))
        {
            codexSelect(game, input.key);
        }
        else if (input.key == key_code::enter)
        {
            acceptSetup(game);
        }

        return;
    }

    game->x = input.x;
    game->y = input.y;
    setup->hint.front() = 0;
    const OptionControl * hit = nullptr;

    handleSetupCursor(game, input, setup, hit);

    if ((input.type == EventType::Down) && (hit != nullptr))
    {
        pressSetupScroll(*game, *hit);
    }

    if ((game->screen == Screen::Codex) && (input.type == EventType::Move))
    {
        // The list and its scrollbar gain and lose focus together.
        setup->focus = hit != nullptr ? hit->id : 0;
    }

    if (input.type == EventType::Up)
    {
        if ((hit != nullptr) && (hit->id == game->pressed))
        {
            choose(game, hit);
        }

        game->pressed = 0;
    }
}
