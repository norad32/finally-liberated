#include "fl/audio/battle_sound.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle_view/announcements.hpp"
#include "fl/battle_view/camera.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/battle_view/markers.hpp"
#include "fl/battle_view/poses.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/battle_view.hpp"
#include "fl/ui/text_rows.hpp"
#include "fl/version.hpp"
#include "ui/button_art.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <print>
#include <span>

namespace menu_layout
{

constexpr int buttonCount = 7;
constexpr int versionMessage = 107;
constexpr int border = 6;
constexpr int bothBorders = 12;
constexpr int windowMargin = 48;
constexpr int buttonSize = 40;
constexpr int buttonInset = 50;
constexpr int exitMessage = 0x2717;
constexpr int disabledMessage = 0x7919;
constexpr int maximumVolume = 127;
constexpr int corner = 16;
constexpr int borderPitch = 24;
constexpr int footerHeight = 60;
constexpr int messageBarLeft = 15;
constexpr int messageBarTop = 456;
constexpr int messageBarWidth = 450;
constexpr int tutorialMessage = 10050;
constexpr int load = 2098;
constexpr int intro = 104;
constexpr int campaign = 100;
constexpr int quickBattle = 101;
constexpr int codex = 2200;
constexpr int tutorial = 106;

} // namespace menu_layout

namespace menu_id
{

constexpr int exitGame = 105;
constexpr int yes = 13;
constexpr int no = 14;

} // namespace menu_id

namespace
{

bool menuControls(Game * game, const char * root, File resourceFile)
{
    static constexpr std::array<int, 7> ids = {
        {
            menu_layout::campaign,
            menu_layout::quickBattle,
            menu_layout::codex,
            menu_layout::load,
            menu_layout::intro,
            menu_layout::tutorial,
            menu_id::exitGame,
        },
    };
    const Reader strings = resource(resourceFile, "MainStr");
    Reader dialog = resource(resourceFile, "Main_Screen");

    if ((game->background.pixels == nullptr) &&
        !message(strings, menu_layout::versionMessage, game->referenceVersion.data(), sizeof game->referenceVersion))
    {
        return false;
    }

    take(&dialog, 4);

    const int dialogWidth = word(&dialog);

    if ((dialogWidth != canvas::width) || (word(&dialog) != canvas::height))
    {
        return false;
    }

    word(&dialog);

    if (word(&dialog) != menu_layout::buttonCount)
    {
        return false;
    }

    for (int i = 0; i < menu_layout::buttonCount; i++)
    {
        Button * button = &game->buttons.at(i);

        if (!readButton(button, root, &dialog) || (button->command != ids.at(i)))
        {
            return false;
        }

        constexpr auto shortcuts = std::to_array("cqelitx");
        button->key = static_cast<unsigned char>(shortcuts.at(i));

        if (!message(strings, button->command, button->hint.data(), sizeof button->hint))
        {
            return false;
        }
    }

    return true;
}

/* Grow by the remainder itself rather than rounding up. */
void fitEdge(int * position, int * size, int limit)
{
    *position -= menu_layout::border;
    *size += menu_layout::bothBorders;
    const int rem = (*size - 32) % 24;

    if ((rem >= menu_layout::bothBorders) && (*size + rem <= limit))
    {
        *position -= rem / 2;
        *size += rem;
    }
    else
    {
        *position += rem / 2;
        *size -= rem;
    }
}

} // namespace

void fitPanel(Rect * rect)
{
    fitEdge(&rect->x, &rect->w, canvas::width);
    fitEdge(&rect->y, &rect->h, canvas::height);
}

namespace
{

bool forEachPromptRow(const Game & game, const char * text, const auto & callback)
{
    constexpr int widest = canvas::width * 85 / 100;
    return forEachTextRow(game.font.asFile(), text, widest, callback);
}

} // namespace

bool layoutPrompt(Game * game, const char * text)
{
    const int advance = textWidth(game->font.asFile(), "W");

    if ((advance == 0) || (game->font.size < 4))
    {
        return false;
    }

    int lines = 0;
    int widest = 0;
    const auto measure = [&](const char * line)
    {
        lines++;
        widest = std::max(widest, textWidth(game->font.asFile(), line));
    };

    if (!forEachPromptRow(*game, text, measure))
    {
        return false;
    }

    const int columns = widest / advance;
    const int width = ((columns < 20 ? 20 : columns) + 4) * advance;
    const int height = ((lines + 2) * art::fontHeight(game->font)) + 60;

    if ((width > canvas::width - menu_layout::windowMargin) || (height > canvas::height - menu_layout::windowMargin))
    {
        return false;
    }

    Rect rect = {.x = (canvas::width - width) / 2, .y = (canvas::height - height) / 2, .w = width, .h = height};
    fitPanel(&rect);
    const int gap = (rect.w - 80) / 3;
    const int x = rect.x + ((rect.w - 80 - (3 * gap)) / 2) + gap;

    for (int i = 0; i < 2; i++)
    {
        Button * button = &game->answers.at(i);
        button->command = menu_id::yes + i;
        button->rect = Rect{
            .x = x + (i * (menu_layout::buttonSize + gap)),
            .y = rect.y + rect.h - menu_layout::buttonInset,
            .w = menu_layout::buttonSize,
            .h = menu_layout::buttonSize,
        };
    }

    /* The frame gets a second adjustment after button placement. */
    fitPanel(&rect);
    game->prompt = rect;
    return true;
}

namespace
{

bool loadInterface(Game * game, const char * root)
{
    Asset resourceFile;

    if (!readAsset(root, "spmarine.res", &resourceFile))
    {
        return false;
    }

    bool valid = menuControls(game, root, resourceFile.asFile());
    resourceFile = {};

    if (!valid || !readAsset(root, "globstr.res", &resourceFile))
    {
        return false;
    }

    valid = message(
        resource(resourceFile.asFile(), "Strings"), menu_layout::exitMessage, game->question.data(), sizeof game->question);
    resourceFile = {};

    if (!valid || !readAsset(root, "win.res", &resourceFile))
    {
        return false;
    }

    valid = message(resource(resourceFile.asFile(), "WindowMess"),
                    menu_layout::disabledMessage,
                    game->disabled.data(),
                    sizeof game->disabled);
    resourceFile = {};
    return valid && readAsset(root, "char1216.fnt", &game->font) &&
           ((game->background.pixels != nullptr) || imageLoad(root, "tga/mainmenu.tga", &game->background, true)) &&
           (game->background.width == canvas::width) && (game->background.height == canvas::height) &&
           imageLoad(root, "mouse.msk", &game->cursor, false) && imageLoad(root, "tga/im0.tga", &game->panel, true) &&
           imageLoad(root, "bin/impbrdrc.img", &game->corner, false) && (game->corner.frames == 4) &&
           imageLoad(root, "bin/impbrdrh.img", &game->horizontal, false) &&
           imageLoad(root, "tga/or0.tga", &game->ork_panel, true) &&
           imageLoad(root, "bin/orkbrdrc.img", &game->ork_corner, false) && (game->ork_corner.frames == 4) &&
           imageLoad(root, "bin/orkbrdrh.img", &game->ork_horizontal, false) &&
           imageLoad(root, "bin/orkbrdrv.img", &game->ork_vertical, false) &&
           imageLoad(root, "bin/impbrdrv.img", &game->vertical, false) && layoutPrompt(game, game->question.data()) &&
           ui::loadButton(game->answers.data(), root, "bin/done.img") &&
           ui::loadButton(&game->answers.at(1), root, "bin/cancel.img");
}

void startPlaylist(Game * game)
{
    // Keep the gameplay random sequence independent of the installed music.
    shuffleTracks(&game->random, game->playlist.data());
    playCinematic(game, "video/SSI_log.smk");
    playCinematic(game, "video/HDIlogo2.smk");
    playCinematic(game, "video/FlIntro.smk");
    game->x = canvas::width / 2;
    game->y = canvas::height / 2;
    game->hover = -1;
    game->screen = Screen::Menu;
    startTrack(game, 1);
}

} // namespace

bool startGame(Game * game, const char * root, const char * ini, uint32_t tick)
{
    game->root = root;
    game->ini = ini;
    game->keyboard_focus = true;
    game->initial_counter = tick;
    game->random.state = 1;
    game->random.counter = game->now = tick;
    game->last_column = game->last_row = -1;
    battle_sound::listen(*game);
    battle_poses::listen(*game);
    battle_effects::listen(*game);
    battle_camera::listen(*game);
    battle_markers::listen(*game);
    battle_announcements::listen(*game);

    if (!readOptions(ini, &game->options))
    {
        return false;
    }

    if (!game->audio_unavailable && !openSamples(game))
    {
        game->audio_unavailable = true;
    }

    game->requested_volume =
        game->options.music > menu_layout::maximumVolume ? menu_layout::maximumVolume : game->options.music;

    if (!game->audio_unavailable)
    {
        startPlaylist(game);
    }

    if (!imageLoad(root, "bin/uniticon.img", &game->unit_icons, false) ||
        !imageLoad(root, "bin/cardicon.img", &game->card_icons, false) || !loadCatalogue(root, &game->catalogue))
    {
        std::println(stderr, "Invalid icon or unit/weapon catalogue");
        return false;
    }

    if (!loadInterface(game, root))
    {
        std::println(stderr, "Invalid menu resources");
        return false;
    }

    if (game->audio_unavailable)
    {
        Asset strings;

        if (!readAsset(root, "globstr.res", &strings))
        {
            return false;
        }

        const bool ok = message(resource(strings.asFile(), "Strings"), 0x271e, game->error.data(), sizeof game->error);
        strings = {};

        if (!ok || !layoutPrompt(game, game->error.data()))
        {
            return false;
        }

        game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
        game->x = canvas::width / 2;
        game->y = canvas::height / 2;
        game->screen = Screen::SoundError;
    }

    return true;
}

void freeGame(Game * game)
{
    if ((game->setup.count != 0) || game->quickBattleSetup)
    {
        closeSetup(game);
    }

    freePicker(&game->picker);
    game->screen = Screen::Closed;
    endSession(game);
    stopTrack(game);
    closeSamples(game);
}

bool loadWallpaper(Game & game, bool ork)
{
    auto & image = game.session.view.wallpapers.at(static_cast<size_t>(ork));
    return (image.pixels != nullptr) || imageLoad(game.root, ork ? "tga/or1.tga" : "tga/im1.tga", &image, true);
}

const Bitmap & wallpaper(const Session & session)
{
    // Four armies leave no valid owner after the battle.
    const auto owner = static_cast<size_t>(session.viewer);
    const bool ork = (owner < session.armies.size()) && (session.armies.at(owner).armyType == army_type::ork);
    return session.view.wallpapers.at(static_cast<size_t>(ork));
}

void framePanel(Game * game, Rect rect, const Image * wall)
{
    Surface * surface = &game->surface;
    const int right = rect.x + rect.w;
    const int bottom = rect.y + rect.h;
    Session * session = &game->session;
    const bool ork = (wall == &game->ork_panel) || (wall == &session->view.wallpapers.at(1));
    const Image * corner = ork ? &game->ork_corner : &game->corner;
    const Image * horizontal = ork ? &game->ork_horizontal : &game->horizontal;
    const Image * vertical = ork ? &game->ork_vertical : &game->vertical;
    /* Both army types use the Imperial wall inside their own border. */
    tile(surface, rect, game->screen == Screen::OptionalWeapons ? &game->panel : wall);

    for (int i = 0; i < 4; i++)
    {
        blit(surface,
             corner,
             i,
             (binary::parity(i) != 0) ? right - menu_layout::corner : rect.x,
             (binary::masked(i, 2U) != 0) ? bottom - menu_layout::corner : rect.y,
             true);
    }

    for (int x = rect.x + menu_layout::corner; x < right - menu_layout::corner; x += menu_layout::borderPitch)
    {
        blit(surface, horizontal, 0, x, rect.y, true);
        blit(surface, horizontal, 0, x, bottom - menu_layout::border, true);
    }

    for (int y = rect.y + menu_layout::corner; y < bottom - menu_layout::corner; y += menu_layout::borderPitch)
    {
        blit(surface, vertical, 0, rect.x, y, true);
        blit(surface, vertical, 0, right - menu_layout::border, y, true);
    }
}

void drawPanel(Game * game, Rect rect)
{
    framePanel(game, rect, &wallpaper(game->session));
}

void drawSaveSlotPanel(Game * game)
{
    Picker * picker = &game->picker;
    const Image * wall =
        (picker->parent == Screen::Battle) || (picker->parent == Screen::StrategicMap) ? &picker->wallpaper : &game->panel;

    if ((picker->parent == Screen::Battle) && (game->session.armies.at(game->session.viewer).armyType == army_type::ork))
    {
        wall = &wallpaper(game->session);
    }

    framePanel(game, picker->bounds, wall);
}

namespace
{

void panel(Game * game, const char * question)
{
    Surface * surface = &game->surface;
    const Rect rect = game->prompt;
    const Image * wall = (game->screen == Screen::Confirm) || (game->screen == Screen::StrategicMapAttack) ||
                                 (game->screen == Screen::SoundError)
                             ? &game->panel
                             : &wallpaper(game->session);

    if (game->screen == Screen::SaveSlotError)
    {
        wall = game->picker.parent == Screen::Battle ? &game->panel : &game->picker.wallpaper;
    }

    framePanel(game, rect, wall);
    int count = 0;

    if (!forEachPromptRow(*game, question, [&count](const char *) { count++; }))
    {
        return;
    }

    int y = rect.y + ((rect.h - menu_layout::footerHeight - (count * art::fontHeight(game->font))) / 2);
    const auto paint = [&](const char * line)
    {
        const int x = (canvas::width / 2) - (textWidth(game->font.asFile(), line) / 2);

        for (int d = -1; d <= 1; d += 2)
        {
            paintText(surface, game->font.asFile(), line, x + d, y, 0);
            paintText(surface, game->font.asFile(), line, x, y + d, 0);
        }

        paintText(surface, game->font.asFile(), line, x, y, palette::white);
        y += art::fontHeight(game->font);
    };
    forEachPromptRow(*game, question, paint);
}

void drawButtons(Game * game, std::span<const Button> buttons, int count, bool active)
{
    for (int i = 0; i < count; i++)
    {
        const Button * button = &storage::at(buttons, i);
        const int state = game->pressed == button->command ? 2 : static_cast<int>(i == game->focus);
        const int frame = active ? state : 0;
        blit(&game->surface, &button->art, frame, button->rect.x, button->rect.y, false);
    }
}

} // namespace

void drawPrompt(Game * game, const char * text)
{
    panel(game, text);
    std::span<const Button> buttons = game->screen == Screen::EndPhase ? game->session.battleView->arrows : game->answers;

    if (game->screen == Screen::Unspent)
    {
        buttons = game->quick_battle_arrows;
    }

    if (game->screen == Screen::StrategicMapOrders)
    {
        buttons = game->session.strategicMap->arrows;
    }

    drawButtons(game,
                buttons,
                (game->screen == Screen::Disabled) || (game->screen == Screen::SaveSlotError) ||
                        (game->screen == Screen::SoundError) || (game->screen == Screen::Vanquished) ||
                        (game->screen == Screen::StrategicMapAttack) || (game->screen == Screen::StrategicMapDone) ||
                        (game->screen == Screen::EmptyArmy) || (game->screen == Screen::DeploymentAreaLimit)
                    ? 1
                    : 2,
                true);
}

namespace
{

void drawSessionScreen(Game * game, Surface * surface, bool picker)
{
    drawSession(game);

    if ((game->screen == Screen::Options) || (picker && (game->picker.parent == Screen::Options)))
    {
        drawOptions(game);
    }

    if (picker)
    {
        drawPicker(game);
    }

    if (game->screen == Screen::Leave)
    {
        drawPrompt(game, game->session.view.leave.data());
    }

    if (game->screen == Screen::DeploymentAreaLimit)
    {
        drawPrompt(game, game->session.view.deploymentAreaWarning.data());
    }

    if (game->screen == Screen::EndPhase)
    {
        const Battle * battle = game->session.battle.get();
        const BattleView & view = *game->session.battleView;
        drawPrompt(game, (battle->noSelection ? view.detachmentDoneQuestion : view.end_question).data());
    }

    if (game->screen == Screen::ShutdownKustomForceField)
    {
        drawPrompt(game, game->session.battleView->kustomForceFieldPrompt.data());
    }

    if (game->screen == Screen::Vanquished)
    {
        drawPrompt(game, game->session.view.caption.data());
    }

    if (game->screen == Screen::Disabled)
    {
        drawPrompt(game, game->session.battleView->order_error.data());
    }

    if (((game->screen == Screen::Deploy) || (game->screen == Screen::Battle)) && (game->session.cursor != 0))
    {
        static constexpr std::array<std::array<int, 2>, 13> hotspots = {
            {
                {7, 2},
                {13, 13},
                {13, 13},
                {13, 13},
                {13, 13},
                {15, 15},
                {15, 15},
                {15, 2},
                {15, 15},
                {15, 15},
                {16, 1},
                {16, 29},
                {10, 19},
            },
        };
        const int index = game->session.cursor;
        blit(surface,
             &game->session.view.cursors,
             index,
             game->x - hotspots.at(index).front(),
             game->y - hotspots.at(index).at(1),
             true);
    }
    else
    {
        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
}

void drawMenuScreen(Game * game, Surface * surface, bool picker)
{
    blit(surface, &game->background, 0, 0, 0, false);
    drawButtons(game, game->buttons, menu_layout::buttonCount, game->screen == Screen::Menu);

    // The message bar covers the label baked into the menu image.
    const bool desktop = game->referenceVersion.front() == '\0';

    if (desktop || (game->hover != -2))
    {
        const char * label = desktop ? app::menuLabel : game->referenceVersion.data();
        const char * hint = game->hover < 0 ? label : game->buttons.at(game->hover).hint.data();
        fill(surface,
             Rect{
                 .x = menu_layout::messageBarLeft,
                 .y = menu_layout::messageBarTop,
                 .w = menu_layout::messageBarWidth,
                 .h = art::fontHeight(game->font),
             },
             palette::paper);
        paintText(surface,
                  game->font.asFile(),
                  ((*game->notice.data()) != 0) ? game->notice.data() : hint,
                  menu_layout::messageBarLeft,
                  menu_layout::messageBarTop,
                  palette::light);
    }

    if (game->screen == Screen::Confirm)
    {
        drawPrompt(game, game->question.data());
    }

    if (game->screen == Screen::Campaign)
    {
        drawSetup(game);
    }

    if (picker)
    {
        drawPicker(game);
    }

    blit(surface, &game->cursor, 0, game->x, game->y, true);
}

} // namespace

void drawGame(Game * game)
{
    Surface * surface = &game->surface;
    const bool campaignOptions = (game->screen == Screen::Campaign) && (game->setup.parent == Screen::StrategicMap);
    const bool picker =
        (game->screen == Screen::LoadSlot) || (game->screen == Screen::SaveSlot) || (game->screen == Screen::SaveSlotError);

    if (((game->screen >= Screen::StrategicMap) && (game->screen <= Screen::StrategicMapAttack)) ||
        (game->screen == Screen::StrategicMapOrders) || (game->screen == Screen::StrategicMapDone) || campaignOptions ||
        (picker && (game->picker.parent == Screen::StrategicMap)))
    {
        drawStrategicMap(game);

        if (campaignOptions)
        {
            drawSetup(game);
        }

        if (picker)
        {
            drawPicker(game);
        }

        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
    else if (game->quickBattleSetup && (game->screen != Screen::Codex))
    {
        drawQuickBattleSetup(game);
        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
    else if ((game->screen == Screen::Codex) || (game->screen == Screen::QuickBattle))
    {
        drawSetup(game);
        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
    else if (game->screen == Screen::CasualtyScreen)
    {
        drawCasualtyScreen(game);
        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
    else if ((game->screen == Screen::Briefing) || (game->screen == Screen::Deploy) || (game->screen == Screen::Leave) ||
             (game->screen == Screen::Battle) || (game->screen == Screen::ShutdownKustomForceField) ||
             (game->screen == Screen::Disabled) || (game->screen == Screen::DeploymentAreaLimit) ||
             (game->screen == Screen::Options) || (game->screen == Screen::EndPhase) ||
             (game->screen == Screen::AlternatePlayerHandover) || (game->screen == Screen::PlayerHandover) ||
             (game->screen == Screen::Vanquished) || (picker && game->session.battle))
    {
        drawSessionScreen(game, surface, picker);
    }
    else if (game->screen == Screen::SoundError)
    {
        drawPrompt(game, game->error.data());
        blit(surface, &game->cursor, 0, game->x, game->y, true);
    }
    else
    {
        drawMenuScreen(game, surface, picker);
    }

    presentRgb(surface);
}

namespace
{

void replayIntro(Game * game)
{
    playCinematic(game, "video/FlIntro.smk");

    if (!game->music)
    {
        startTrack(game, 1);
    }

    /* Reopening the menu repaints the background but retains the last help ID. Redraw help
       only when that ID changes. */
    game->replayed_hover = game->hover;
    game->hover = -2;
}

void leavePrompt(Game * game)
{
    const auto previous = game->session.battle ? Screen::Battle : Screen::Deploy;
    game->screen = game->screen == Screen::Leave ? previous : Screen::Menu;
    game->hover = -2;
    game->replayed_hover = -2;
    game->notice.front() = 0;
}

void activateMainMenu(Game * game, int command)
{
    if (command == menu_id::exitGame)
    {
        layoutPrompt(game, game->question.data());
        game->screen = Screen::Confirm;
    }
    else if (command == menu_layout::load)
    {
        openPicker(game, false);
    }
    else if (command == menu_layout::intro)
    {
        replayIntro(game);
    }
    else if ((command == menu_layout::campaign) || (command == menu_layout::quickBattle) || (command == menu_layout::codex))
    {
        const auto setupScreen = command == menu_layout::quickBattle ? Screen::QuickBattle : Screen::Codex;
        openSetup(game, command == menu_layout::campaign ? Screen::Campaign : setupScreen);
    }
    else if (command == menu_layout::tutorial)
    {
        if (!beginTutorial(game))
        {
            endSession(game);
            game->hover = -1;
            strcpy(game->notice.data(), "Cannot load tutorial data.");
        }
    }
    else if (command == menu_id::yes)
    {
        if (game->screen == Screen::Leave)
        {
            endSession(game);
        }
        else
        {
            game->screen = Screen::Closed;
        }
    }
    else if (command == menu_id::no)
    {
        leavePrompt(game);
    }
    else
    {
        game->hover = -1;
        text::write(game->notice, "Command %d is not ported yet.", command);
    }
}

void activate(Game * game, int command)
{
    if (game->screen != Screen::SoundError)
    {
        clickSound(game);
    }

    game->pressed = 0;
    game->focus = 0;

    if (game->screen == Screen::SoundError)
    {
        startPlaylist(game);
    }
    else if (game->screen == Screen::Vanquished)
    {
        finishTurn(*game);
    }
    else if (game->screen == Screen::ShutdownKustomForceField)
    {
        Unit * unit = &game->session.units.at(game->session.selected);

        if (command == menu_id::yes)
        {
            unit->shieldsDown = unit->shields;
        }

        message(resource(game->session.view.messages.asFile(), "MouseMess"),
                menu_layout::tutorialMessage,
                game->notice.data(),
                sizeof game->notice);
        game->screen = Screen::Battle;
    }
    else if (game->screen == Screen::DeploymentAreaLimit)
    {
        game->screen = Screen::Deploy;
    }
    else if (game->screen == Screen::EndPhase)
    {
        if ((command != menu_id::yes) || !submit(*game, battle_order::EndPhase{}))
        {
            game->screen = Screen::Battle;
        }
    }
    else if (game->screen == Screen::Disabled)
    {
        if (!game->session.battleView->errorKeepsHint)
        {
            game->notice.front() = 0;
        }

        game->session.battleView->exposed = game->prompt;
        game->screen = Screen::Battle;

        if (game->session.battleView->leaveAfterError)
        {
            game->session.battleView->leaveAfterError = false;
            battleInput(game, {.type = EventType::Key, .key = key_code::backspace});
        }
    }
    else
    {
        activateMainMenu(game, command);
    }
}

} // namespace

namespace
{

bool dispatchScreen(Game * game, Input input)
{
    if (((game->screen >= Screen::StrategicMap) && (game->screen <= Screen::StrategicMapAttack)) ||
        (game->screen == Screen::StrategicMapOrders) || (game->screen == Screen::StrategicMapDone))
    {
        handleStrategicMapInput(game, input);
        return true;
    }

    if ((game->screen == Screen::LoadSlot) || (game->screen == Screen::SaveSlot) || (game->screen == Screen::SaveSlotError))
    {
        pickerInput(game, input);
        return true;
    }

    if (game->screen == Screen::Options)
    {
        optionsInput(game, input);
        return true;
    }

    if (game->screen == Screen::Battle)
    {
        if (!map_input::deferBattleMotion(*game, input))
        {
            battleInput(game, input);
        }

        return true;
    }

    if ((game->screen == Screen::Briefing) || (game->screen == Screen::Deploy) ||
        (game->screen == Screen::AlternatePlayerHandover) || (game->screen == Screen::PlayerHandover))
    {
        handoverAndDeploymentInput(game, input);
        return true;
    }

    return false;
}

void handleMenuKey(Game * game, Input input, std::span<const Button> buttons, int n)
{
    if (input.key == key_code::escape)
    {
        activate(game, game->screen == Screen::Menu ? menu_id::exitGame : menu_id::no);
    }
    else if (input.key == key_code::enter)
    {
        activate(game, storage::at(buttons, game->focus).command);
    }
    else if (input.key == key_code::tab)
    {
        game->focus = (game->focus + 1) % n;
    }
    else
    {
        for (int i = 0; i < n; i++)
        {
            if ((input.key != 0) && (input.key == storage::at(buttons, i).key))
            {
                activate(game, storage::at(buttons, i).command);
                break;
            }
        }
    }
}

void handleMenuCursor(Game * game, Input input, std::span<const Button> buttons, int n)
{
    game->x = input.x;
    game->y = input.y;
    int hit = -1;

    for (int i = 0; i < n; i++)
    {
        const Rect rect = storage::at(buttons, i).rect;

        if ((input.x >= rect.x) && (input.y >= rect.y) && (input.x < rect.x + rect.w) && (input.y < rect.y + rect.h))
        {
            hit = i;
        }
    }

    if (game->screen == Screen::Menu)
    {
        if ((game->hover != -2) || (hit != game->replayed_hover))
        {
            game->hover = hit;
        }

        game->notice.front() = 0;
    }

    if (hit >= 0)
    {
        game->focus = hit;
    }

    if (input.type == EventType::Down)
    {
        game->pressed = hit < 0 ? 0 : storage::at(buttons, hit).command;
    }

    if (input.type == EventType::Up)
    {
        if ((hit >= 0) && (game->pressed == storage::at(buttons, hit).command))
        {
            activate(game, game->pressed);
        }

        game->pressed = 0;
    }
}

int facingToCursor(const Session & session, const Unit & unit, Input input)
{
    const auto position = unit.position;
    int x = position.x * board::tilePixels;
    int y = groundY(session.map, position) - unit.altitude;

    if ((unit.flags & unit_flag::squad) != 0U)
    {
        if (unit.arrived || unit.route.active)
        {
            x = unit.squadMembers.at(4).x;
            y = unit.squadMembers.at(4).y;
        }
        else
        {
            const Pixel offset = memberOffset(unit, 4);
            x += offset.x;
            y += offset.y;
        }
    }

    const int targetX = (session.left * board::tilePixels) + (input.x * board::fullZoom / session.zoom);
    const int targetY = (session.top * board::tilePixels) + (input.y * board::fullZoom / session.zoom);
    return board::pointDirection(targetX - x, targetY - y);
}

bool handleRightButton(Game & game, Input input)
{
    if (((input.type != EventType::Down) && (input.type != EventType::Up)) ||
        (binary::masked(input.key, cursor_button::cursorRight) == 0) || (game.screen == Screen::CompanyScreen) ||
        (game.screen == Screen::Army))
    {
        return false;
    }

    auto & session = game.session;

    if ((input.type != EventType::Down) || ((game.screen != Screen::Deploy) && (game.screen != Screen::Battle)) ||
        (input.x < 0) || (input.x >= session.map.viewWidth()) || (static_cast<unsigned>(input.y) >= viewport::height))
    {
        return true;
    }

    if (session.battle && (!session.battle->activity.idle() || (session.currentPlayer != session.viewer)))
    {
        return true;
    }

    const auto * picked = pickUnit(&session, input.x, input.y);

    if (picked != nullptr)
    {
        codex::openFromMap(game, session.units.at(picked->owner - 1).unitType);
        return true;
    }

    if ((session.selected < 0) || (session.selected >= session.count) || (session.review != 0) ||
        (session.battle && session.battle->noSelection))
    {
        return true;
    }

    const Unit & unit = session.units.at(session.selected);

    if (mapTile(session.map, unit.position.x, unit.position.y) == nullptr)
    {
        return true;
    }

    const int facing = facingToCursor(session, unit, input);

    if (game.screen == Screen::Deploy)
    {
        map_input::rotateDeployment(game, facing);
    }
    else if (facing != board::facing(unit.position.facing))
    {
        // The facing dial repaints on right-down, the old button highlight on the next hover poll.
        session.battleView->key_hover = session.battleView->displayedHover;
        session.battleView->await_hover = true;
        session.battleView->panelFacing = facing;
        rotateSelected(session, facing);
    }

    return true;
}

} // namespace

namespace scroll_bar
{

namespace
{

constexpr uint32_t arrowDelayMs = 401;
constexpr uint32_t arrowRepeatMs = 76;
constexpr uint32_t pageDelayMs = 141;
constexpr uint32_t pageRepeatMs = 71;

int offset(int travel, int index, int count)
{
    return count > 1 ? travel * index / (count - 1) : 0;
}

int position(const Game & game, Rect bar)
{
    return bar.w > bar.h ? game.x - bar.x : game.y - bar.y;
}

int stepAt(const Game & game, const ScrollHold & hold)
{
    const int scrollPosition = position(game, hold.bar);
    const int length = std::max(hold.bar.w, hold.bar.h);

    if ((scrollPosition < side) || (scrollPosition >= length - side))
    {
        return scrollPosition < side ? -1 : 1;
    }

    const int start = side + offset(length - fixedHeight, hold.index, hold.count);

    if ((scrollPosition < start) || (scrollPosition >= start + side))
    {
        return scrollPosition < start ? -hold.page : hold.page;
    }

    return 0;
}

void change(Game & game, int value)
{
    auto & hold = game.scrollHold;
    const int next = std::clamp(value, 0, hold.count - 1);

    if (next != hold.index)
    {
        hold.index = next;
        hold.select(game, next);
    }
}

// Drawing divides by count - 1, dragging by count.
void centreThumb(Game & game)
{
    const auto & hold = game.scrollHold;
    const int travel = std::max(hold.bar.w, hold.bar.h) - fixedHeight;
    const int distance = position(game, hold.bar) - (fixedHeight / 2);
    change(game, hold.count * distance / travel);
}

} // namespace

void draw(Game & game, const Bitmap & art, Rect bar, int index, int count, bool focus)
{
    const int top = bar.y + side + offset(bar.h - fixedHeight, index, count);
    const int highlight = static_cast<int>(focus);
    const int thumb = game.scrollHold.dragging(bar) ? 2 : highlight;
    blit(&game.surface, &art, highlight, bar.x, bar.y, false);
    blit(&game.surface, &art, bottomFrame + highlight, bar.x, bar.y + bar.h - side, false);
    blit(&game.surface, &art, thumbFrame + thumb, bar.x, top, false);
}

void press(Game & game, Rect bar, int index, int count, int page, ScrollHold::Select select)
{
    if ((count <= 1) || (std::max(bar.w, bar.h) <= fixedHeight))
    {
        return;
    }

    auto & hold = game.scrollHold;
    hold = {
        .bar = bar,
        .screen = game.screen,
        .select = select,
        .count = count,
        .index = index,
        .page = page,
        .started = game.now,
    };
    hold.step = stepAt(game, hold);
    hold.delay = abs(hold.step) == 1 ? arrowDelayMs : pageDelayMs;
    game.session.view.cursorOnMap = false;

    if (hold.step == 0)
    {
        centreThumb(game);
    }
    else
    {
        change(game, index + hold.step);
    }
}

void repeat(Game & game)
{
    auto & hold = game.scrollHold;

    if ((hold.select == nullptr) || (hold.screen != game.screen) || (hold.step == 0) || (game.now - hold.started < hold.delay))
    {
        return;
    }

    const Rect bar = hold.bar;

    if ((game.x >= bar.x) && (game.x < bar.x + bar.w) && (game.y >= bar.y) && (game.y < bar.y + bar.h) &&
        (stepAt(game, hold) == hold.step))
    {
        hold.started = game.now;
        hold.delay = abs(hold.step) == 1 ? arrowRepeatMs : pageRepeatMs;
        change(game, hold.index + hold.step);
    }
}

void cancel(Game & game)
{
    game.scrollHold = {};
    game.pressed = 0;

    if (game.session.battle)
    {
        game.session.battleView->optionsScreen.dragging = 0;
    }
}

namespace
{

bool handleHold(Game & game, Input input)
{
    const auto & hold = game.scrollHold;

    if (hold.select == nullptr)
    {
        return false;
    }

    if ((hold.screen != game.screen) || ((input.type != EventType::Move) && (input.type != EventType::Up)))
    {
        cancel(game);
        return false;
    }

    game.x = input.x;
    game.y = input.y;

    if (input.type == EventType::Up)
    {
        cancel(game);
    }
    else if (hold.step == 0)
    {
        centreThumb(game);
    }

    return true;
}

} // namespace

} // namespace scroll_bar

void handleInput(Game * game, Input input)
{
    if (game->screen == Screen::Closed)
    {
        return;
    }

    if (input.type == EventType::KeyboardFocus)
    {
        scroll_bar::cancel(*game);
        game->keyboard_focus = input.key != 0;
        game->session.view.cursorOnMap = false;
        game->session.view.edgeTicks = 0;
        return;
    }

    if ((input.type == EventType::Key) && !game->keyboard_focus)
    {
        return;
    }

    if (handleRightButton(*game, input) || scroll_bar::handleHold(*game, input))
    {
        return;
    }

    if (input.type == EventType::Move)
    {
        game->cursor_moved = true;
        game->session.view.cursorOnMap =
            (game->screen == Screen::Deploy) || (game->screen == Screen::Battle) || (game->screen == Screen::StrategicMap);
    }

    if (game->quickBattleSetup && (game->screen != Screen::Codex))
    {
        quickBattleInput(game, input);
        return;
    }

    if ((game->screen == Screen::Campaign) || (game->screen == Screen::QuickBattle) || (game->screen == Screen::Codex))
    {
        setupInput(game, input);
        return;
    }

    if (game->screen == Screen::CasualtyScreen)
    {
        casualtyScreenInput(game, input);
        return;
    }

    if (dispatchScreen(game, input))
    {
        return;
    }

    std::span<const Button> buttons = game->answers;

    if (game->screen == Screen::Menu)
    {
        buttons = game->buttons;
    }

    if (game->screen == Screen::EndPhase)
    {
        buttons = game->session.battleView->arrows;
    }

    const int answers = (game->screen == Screen::Disabled) || (game->screen == Screen::DeploymentAreaLimit) ||
                                (game->screen == Screen::Vanquished) || (game->screen == Screen::SoundError)
                            ? 1
                            : 2;
    const int n = game->screen == Screen::Menu ? static_cast<int>(game->buttons.size()) : answers;

    if (input.type == EventType::Quit)
    {
        activate(game, game->screen == Screen::Menu ? menu_id::exitGame : menu_id::yes);
    }
    else if (input.type == EventType::Key)
    {
        handleMenuKey(game, input, buttons, n);
    }
    else
    {
        handleMenuCursor(game, input, buttons, n);
    }
}
