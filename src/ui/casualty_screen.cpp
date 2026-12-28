#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace casualty_screen_layout
{

constexpr int titleMessage = 112;
constexpr int rankBytes = 32;
constexpr int imperialRank = 2000;
constexpr int orkRank = 2010;
constexpr int rankLimit = 8;
constexpr int dialogPrefix = 12;
constexpr int controlCount = 6;
constexpr int listControl = 997;
constexpr int dialogTail = 30;
constexpr int accept = 102;
constexpr int casualtyHeadingMessage = 113;
constexpr int labelMessage = 114;
constexpr int bannerWidth = 339;
constexpr int bannerHeight = 141;
constexpr int loserFrame = 5;
constexpr int listInset = 20;
constexpr int listRight = 302;
constexpr int selectedShade = 0x9ce7;
constexpr int rowShade = 0x8421;
constexpr int headerBand = 40;
constexpr int selectedHeader = 0xc800;
constexpr int headerShade = 0xb000;
constexpr int rowHeight = 200;
constexpr int rowWidth = 282;
constexpr int rightEdge = 301;
constexpr int captionBytes = 96;
constexpr int rowCentre = 161;
constexpr int lineGap = 5;
constexpr int detailOffset = 20;
constexpr int headerHeight = 45;
constexpr int unitX = 30;
constexpr int secondLine = 10;
constexpr int detailX = 35;
constexpr int unitPitch = 36;
constexpr int listWidth = 300;
constexpr int listHeight = 400;
constexpr Rect bar = {.x = 303, .y = 21, .w = 16, .h = 398};
constexpr int scrollRight = 320;
constexpr int listBottom = 420;
constexpr int summaryX = 340;
constexpr int summaryY = 120;
constexpr int firstCompanyY = 130;
constexpr int companyX = 360;
constexpr int scoreX = 380;
constexpr int titleTop = 40;
constexpr int scoreBytes = 16;
constexpr int rightScore = 580;
constexpr int bannerLeft = 321;
constexpr int bannerY = 170;
constexpr int titleCentre = 170;
constexpr int unitTop = 65;
constexpr int detailTop = 85;
constexpr unsigned reinforced = 16U;
constexpr int defenceTurn = 10;

} // namespace casualty_screen_layout

/* A new detachment starts at its purchased experience. Only survivors still at rank one
   after attrition make a promotion draw. */
namespace
{

void reviewDetachment(Game * game,
                      Session * session,
                      const std::array<const DetachmentCard *, map_limits::detachmentSlots> & cards,
                      int detachment)
{
    RegimentRoster * army = &session->armies.at(session->viewer).roster;
    int alive = 0;
    const int count = (session->campaignRegimentCount != 0) ? army->strength.at(detachment) : cards.at(detachment)->count;
    unsigned live = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit->armyIndex != session->viewer) || (unit->detachment != detachment) ||
            ((unit->flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        alive++;

        /* Fill the first unclaimed occurrence of the unit type even on a mixed detachment card. */
        for (int j = 0; j < cards.at(detachment)->count; j++)
        {
            const unsigned bit = regiment_record::unitBit(j);

            if (((live & bit) != 0U) || (cards.at(detachment)->unitTypes.at(j)->key != unit->unitType->key))
            {
                continue;
            }

            live |= bit;
            break;
        }
    }

    if (session->campaignRegimentCount != 0)
    {
        army->strength.at(detachment) = alive;
        army->live.at(detachment) = live;
    }

    session->view.casualtyScreen.lost.at(detachment) = count - alive;
    int rank = ((session->flags & session_flag::quickBattle) != 0)
                   ? cards.at(detachment)->experience
                   : detachmentExperience(*session, session->viewer, detachment);

    if ((alive <= count / 2) && (rank != 0))
    {
        rank--;
    }

    if (alive == 0)
    {
        rank = 0;
    }
    else if ((rank == 0) || ((rank < 2) && (binary::masked(drawAt(&game->random, "review_roster:1"), 3U) == 0)))
    {
        rank++;
    }

    session->view.casualtyScreen.rank.at(detachment) = rank;
}

void reviewRoster(Game * game)
{
    Session * session = &game->session;
    const auto & cards = session->armies.at(session->viewer).cards;

    for (int detachment = 0; (detachment < board::detachmentSlots) && (cards.at(detachment) != nullptr); detachment++)
    {
        reviewDetachment(game, session, cards, detachment);
    }
}

bool won(const Session * session)
{
    return session->armies.at(session->viewer).moraleScore > 0;
}

void loadRewardLabels(const Game * game, Session * session, const Reader & text, bool & ok)
{
    if (ok && (!session->awarded_army.empty()))
    {
        ok = message(text,
                     casualty_screen_layout::titleMessage,
                     session->view.casualtyScreen.reward_title.data(),
                     sizeof session->view.casualtyScreen.reward_title);
        Asset strings;

        if (!readAsset(game->root, "globstr.res", &strings))
        {
            ok = false;
        }
        else
        {
            const Reader ranks = resource(strings.asFile(), "Strings");

            for (int i = 0; ok && (i < 4); i++)
            {
                constexpr size_t rewardMask = 30;

                if ((storage::at(std::span{session->awarded_army}, rewardMask) & binary::bit(i)) == 0U)
                {
                    continue;
                }

                const auto & companyCommander = session->view.casualtyScreen.reward.companyCommanders.at(i);
                const int level = companyCommander.at(record_size::titleBytes);
                std::array<char, casualty_screen_layout::rankBytes> rank{};
                ok = message(ranks,
                             ((companyCommander.at(record_size::titleBytes + 3) != 0U) ? casualty_screen_layout::imperialRank
                                                                                       : casualty_screen_layout::orkRank) +
                                 (level >= casualty_screen_layout::rankLimit ? 4 : level / 2),
                             rank.data(),
                             sizeof rank);

                if (ok)
                {
                    text::write(session->view.casualtyScreen.rewardCompanyCommander.at(i),
                                "%s %.24s",
                                rank.data(),
                                text::field<record_size::titleBytes>(companyCommander).data());
                }
            }

            strings = {};
        }
    }
}

bool casualtyScreenAssets(Game * game)
{
    Session * session = &game->session;
    Asset resourceFile;

    if (!readAsset(game->root, "spmarine.res", &resourceFile))
    {
        return false;
    }

    Reader dialog = resource(resourceFile.asFile(), "Vic_Def");
    const Reader text = resource(resourceFile.asFile(), "VICStr");
    std::array<char, game_limits::labelBytes> label{};
    take(&dialog, casualty_screen_layout::dialogPrefix);
    const auto controlCount = dword(&dialog);
    bool ok = (controlCount == casualty_screen_layout::controlCount) &&
              (dword(&dialog) == casualty_screen_layout::listControl) &&
              (take(&dialog, casualty_screen_layout::dialogTail) != nullptr) &&
              readButton(&session->view.casualtyScreen.done, game->root, &dialog) &&
              (session->view.casualtyScreen.done.command == casualty_screen_layout::accept) &&
              message(text,
                      casualty_screen_layout::casualtyHeadingMessage,
                      session->view.casualtyScreen.title.data(),
                      sizeof session->view.casualtyScreen.title) &&
              message(text, casualty_screen_layout::labelMessage, label.data(), sizeof label);

    loadRewardLabels(game, session, text, ok);

    resourceFile = {};
    const char * number = ok ? strstr(label.data(), "%d") : nullptr;

    if (number == nullptr)
    {
        return false;
    }

    for (int i = 0; i < session->armyCount; i++)
    {
        text::write(session->view.casualtyScreen.players.at(i),
                    "%.*s%d%s",
                    static_cast<int>(number - label.data()),
                    label.data(),
                    i + 1,
                    &label.at(static_cast<size_t>(number - label.data()) + 2));
    }

    // The two army types always oppose each other.
    const bool imperial = (session->armies.at(session->viewer).armyType == army_type::imperial) == won(session);

    if (!imageLoad(
            game->root, imperial ? "tga/imp_adv1.tga" : "tga/orkasult.tga", &session->view.casualtyScreen.background, true))
    {
        return false;
    }

    if (!won(session) && (!imageLoad(game->root, "bin/defeat.img", &session->view.casualtyScreen.banner, false) ||
                          (session->view.casualtyScreen.banner.width != casualty_screen_layout::bannerWidth) ||
                          (session->view.casualtyScreen.banner.height != casualty_screen_layout::bannerHeight)))
    {
        return false;
    }

    return true;
}

void prepareCasualtyScreen(Session * session)
{
    if (((session->flags & session_flag::quickBattle) != 0) ||
        ((((session->flags & session_flag::opening) != 0) || (session->campaignRegimentCount != 0)) && won(session)))
    {
        if (((session->flags & session_flag::opening) != 0) && !session->restored)
        {
            session->armies.front().roster.mask = 1;
            memcpy(session->view.casualtyScreen.labels.front().data(), session->company.data(), sizeof session->company);
            memcpy(session->armies.front().roster.companyCommander.front().data(),
                   session->companyCommander.data(),
                   record_size::titleBytes);

            for (int i = 0; i < 4; i++)
            {
                session->armies.front().roster.serial.at(i) = i + 1;
            }
        }

        for (int i = 0; i < 4; i++)
        {
            if ((session->armies.at(session->viewer).roster.mask & binary::bit(i)) != 0U)
            {
                session->view.casualtyScreen.rows.at(session->view.casualtyScreen.count++) = i;
            }
        }

        while (session->view.casualtyScreen.count < 2)
        {
            session->view.casualtyScreen.rows.at(session->view.casualtyScreen.count++) = -1;
        }
    }
}

void showCasualtyScreen(Game * game, int viewer)
{
    Session * session = &game->session;
    session->viewer = viewer;
    session->view.casualtyScreen.selected = session->view.casualtyScreen.first = session->view.casualtyScreen.count = 0;
    session->victory = won(session);

    if ((session->campaignRegimentCount != 0) && session->victory)
    {
        session->noCompanyCommander = true;

        for (int i = 0; i < session->count; i++)
        {
            const Unit * unit = &session->units.at(i);

            if ((unit->armyIndex != 0) && (unit->detachment == 0) && ((unit->flags & unit_flag::destroyed) == 0U))
            {
                session->noCompanyCommander = false;
            }
        }
    }

    if (((session->campaignRegimentCount != 0) && session->victory && !settleRegion(game)) || !casualtyScreenAssets(game))
    {
        endSession(game);
        game->hover = -1;
        strcpy(game->notice.data(), "Cannot load the Casualty Screen.");
        return;
    }

    reviewRoster(game);

    prepareCasualtyScreen(session);

    session->view.casualtyScreen.track =
        (won(session) ? 3 : casualty_screen_layout::loserFrame) + (drawAt(&game->random, "result_events:1") % 2);
    startTrack(game, session->view.casualtyScreen.track);
    game->pressed = game->focus = 0;
    game->screen = Screen::CasualtyScreen;
}

} // namespace

void reviewResult(Game * game)
{
    endBattle(game);
    game->session.currentPlayer = 0;
    showCasualtyScreen(game, firstHuman(game->session));
}

namespace
{

void outline(Surface * out, File font, int x, int y, const char * text, int ink)
{
    static constexpr std::array<int, 4> dx = {{0, 1, 0, -1}};
    static constexpr std::array<int, 4> dy = {{-1, 0, 1, 0}};

    for (int i = 0; i < 4; i++)
    {
        paintText(out, font, text, x + dx.at(i), y + dy.at(i), palette::paper);
    }

    paintText(out, font, text, x, y, ink);
}

void label(Game * game, int x, int y, const char * text, int ink)
{
    outline(&game->surface, game->font.asFile(), x, y, text, ink);
}

void shadeCompanyRow(int y, bool selected, Surface * out, int j)
{
    for (int i = casualty_screen_layout::listInset; i < casualty_screen_layout::listRight; i++)
    {
        uint16_t * p = &out->pixels.at(j).at(i);
        *p = composite(selected ? casualty_screen_layout::selectedShade : casualty_screen_layout::rowShade, *p);

        if (j < y + casualty_screen_layout::headerBand)
        {
            *p = composite(selected ? casualty_screen_layout::selectedHeader : casualty_screen_layout::headerShade, *p);
        }
    }
}

/* Each row is tinted against the original background, including the empty row added when
   only one company took part. */
void companyRow(Game * game, int company, int y, bool selected)
{
    Surface * out = &game->surface;
    Session * session = &game->session;

    for (int j = y; j < y + casualty_screen_layout::rowHeight; j++)
    {
        shadeCompanyRow(y, selected, out, j);
    }

    fill(out,
         Rect{.x = casualty_screen_layout::listInset, .y = y, .w = casualty_screen_layout::rowWidth, .h = 1},
         palette::highlight);
    fill(out,
         Rect{.x = casualty_screen_layout::listInset, .y = y, .w = 1, .h = casualty_screen_layout::rowHeight},
         palette::highlight);
    fill(out,
         Rect{.x = casualty_screen_layout::rightEdge, .y = y, .w = 1, .h = casualty_screen_layout::rowHeight},
         palette::dim);

    if (company < 0)
    {
        return;
    }

    /* Halve the unconverted 555 white using the display's 565 masks before converting the text
       colour. */
    const int ink = selected ? palette::light : palette::half(palette::white);
    const RegimentRoster * army = &session->armies.at(session->viewer).roster;
    const auto name = text::field<record_size::titleBytes>(army->companyCommander.at(company));
    std::array<char, casualty_screen_layout::captionBytes> text{};
    text::write(text, "%s", name.data());
    label(game,
          casualty_screen_layout::rowCentre - (textWidth(game->font.asFile(), text.data()) / 2),
          y + casualty_screen_layout::lineGap,
          text.data(),
          ink);
    const int number =
        (session->restored && !isHotseat(*session)) || (session->campaignRegimentCount != 0)
            ? static_cast<int>(strtol(session->view.casualtyScreen.labels.at(company).front().data(), nullptr, 10))
            : company + 1;
    text::write(text, "Company %d    %s", number, session->view.casualtyScreen.labels.at(company).at(1).data());
    label(game,
          casualty_screen_layout::rowCentre - (textWidth(game->font.asFile(), text.data()) / 2),
          y + casualty_screen_layout::detailOffset,
          text.data(),
          ink);
    y += casualty_screen_layout::headerHeight;
    const auto & cards = session->armies.at(session->viewer).cards;

    for (int i = 0; (i < board::detachmentSlots) && (cards.at(i) != nullptr); i++)
    {
        if (std::cmp_not_equal(session->armies.at(session->viewer).company.at(i), company))
        {
            continue;
        }

        text::write(text, "Detachment %d", static_cast<int8_t>(army->serial.at(i)));
        outline(out, session->view.small_font.asFile(), casualty_screen_layout::unitX, y, text.data(), ink);
        outline(out,
                session->view.small_font.asFile(),
                casualty_screen_layout::unitX,
                y + casualty_screen_layout::secondLine,
                army->detachmentCommanders.at(i).data(),
                ink);
        const int lost = session->view.casualtyScreen.lost.at(i);

        if (lost != 0)
        {
            text::write(text, "Lost %d unit%s - %s.", lost, lost == 1 ? "" : "s", cards.at(i)->name.data());
        }
        else
        {
            strcpy(text.data(), "Sustained no losses.");
        }

        outline(out,
                session->view.small_font.asFile(),
                casualty_screen_layout::detailX,
                y + casualty_screen_layout::detailOffset,
                text.data(),
                selected ? palette::white : ink);
        y += casualty_screen_layout::unitPitch;
    }
}

void companyList(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    bevel(out,
          Rect{
              .x = casualty_screen_layout::listInset,
              .y = casualty_screen_layout::listInset,
              .w = casualty_screen_layout::listWidth,
              .h = casualty_screen_layout::listHeight,
          },
          1,
          true);

    for (int row = 0; row < 2; row++)
    {
        const int index = session->view.casualtyScreen.first + row;
        companyRow(game,
                   session->view.casualtyScreen.rows.at(index),
                   casualty_screen_layout::listInset + (row * casualty_screen_layout::rowHeight),
                   index == session->view.casualtyScreen.selected);
    }

    bevel(out, casualty_screen_layout::bar, 1, true);
    fill(out, casualty_screen_layout::bar, palette::paper);
    scroll_bar::draw(*game,
                     session->view.scroll,
                     casualty_screen_layout::bar,
                     session->view.casualtyScreen.selected,
                     session->view.casualtyScreen.count,
                     true);
}

void selectCasualtyRow(Game & game, int index)
{
    auto & casualtyScreen = game.session.view.casualtyScreen;

    if ((index >= 0) && (index < casualtyScreen.count))
    {
        casualtyScreen.selected = index;
        casualtyScreen.first = std::clamp(casualtyScreen.first, index - 1, index);
    }
}

void selectCompany(Game & game, Input input)
{
    const auto * session = &game.session;
    int index = session->view.casualtyScreen.selected;

    if (input.type == EventType::Key)
    {
        if (input.key == key_code::keyUp)
        {
            index--;
        }

        if (input.key == key_code::keyDown)
        {
            index++;
        }

        if (input.key == key_code::keyHome)
        {
            index = 0;
        }

        if (input.key == key_code::keyEnd)
        {
            index = session->view.casualtyScreen.count - 1;
        }
    }
    else if ((input.type == EventType::Down) && (input.x >= casualty_screen_layout::listInset) &&
             (input.x < casualty_screen_layout::scrollRight) && (input.y >= casualty_screen_layout::listInset) &&
             (input.y < casualty_screen_layout::listBottom))
    {
        if (input.x < casualty_screen_layout::listRight)
        {
            index = session->view.casualtyScreen.first +
                    ((input.y - casualty_screen_layout::listInset) / casualty_screen_layout::rowHeight);
        }
        else
        {
            game.x = input.x;
            game.y = input.y;
            scroll_bar::press(
                game, casualty_screen_layout::bar, index, session->view.casualtyScreen.count, 2, selectCasualtyRow);
            return;
        }
    }

    selectCasualtyRow(game, index);
}

} // namespace

namespace
{

void drawCasualtyDetails(Game * game, Session * session)
{
    const int line = art::fontHeight(game->font);
    label(game,
          casualty_screen_layout::summaryX,
          casualty_screen_layout::summaryY,
          session->view.casualtyScreen.reward_title.data(),
          palette::red);
    const Regiment * reward = &session->view.casualtyScreen.reward;
    int y = casualty_screen_layout::firstCompanyY + line;

    for (int company = 0; company < 4; company++)
    {
        constexpr size_t rewardMask = 30;

        if ((storage::at(std::span{session->awarded_army}, rewardMask) & binary::bit(company)) == 0U)
        {
            continue;
        }

        label(game,
              casualty_screen_layout::summaryX,
              y,
              session->view.casualtyScreen.rewardCompanyCommander.at(company).data(),
              palette::red);
        y += line + casualty_screen_layout::lineGap;

        for (int i = 0; i < reward->detachmentCount; i++)
        {
            if (std::cmp_not_equal(reward->company.at(i), company))
            {
                continue;
            }

            const DetachmentCard * card = findDetachmentCard(&game->catalogue, reward->keys.at(i));

            if (card != nullptr)
            {
                label(game, casualty_screen_layout::companyX, y, card->name.data(), palette::red);
            }

            y += line;
        }
    }
}

} // namespace

void drawCasualtyScreen(Game * game)
{
    Session * session = &game->session;
    Surface * out = &game->surface;
    blit(out, &session->view.casualtyScreen.background, 0, 0, 0, false);

    if (session->view.casualtyScreen.count != 0)
    {
        companyList(game);
    }

    label(game,
          casualty_screen_layout::scoreX,
          casualty_screen_layout::titleTop,
          session->view.casualtyScreen.title.data(),
          palette::bevelCorner);

    for (int i = 0; i < session->armyCount; i++)
    {
        std::array<char, casualty_screen_layout::scoreBytes> score{};
        const int y = 60 + (i * 15);
        const int ink = palette::armies.at(i);
        label(game, casualty_screen_layout::scoreX, y, session->view.casualtyScreen.players.at(i).data(), ink);
        text::write(score, "%d", session->armies.at(i).moraleScore);
        label(game, casualty_screen_layout::rightScore - textWidth(game->font.asFile(), score.data()), y, score.data(), ink);
    }

    if (!won(session))
    {
        for (int y = 0; y < casualty_screen_layout::bannerHeight; y++)
        {
            for (int x = casualty_screen_layout::bannerLeft; x < canvas::width; x++)
            {
                constexpr int bannerLeft = 310;
                const auto & banner = session->view.casualtyScreen.banner;
                const unsigned v = storage::at(banner.view(), (y * banner.width) + x - bannerLeft);
                const uint16_t source = ((v & 0xffc0U) >> 1U) | (v & 31U) | ((v & 32U) << 10U);
                uint16_t * destination = &out->pixels.at(casualty_screen_layout::bannerY + y).at(x);
                *destination = composite(source, *destination);
            }
        }
    }
    else if (!session->awarded_army.empty())
    {
        drawCasualtyDetails(game, session);
    }
    else if (session->view.casualtyScreen.count == 0)
    {
        std::array<char, casualty_screen_layout::captionBytes> text{};
        text::write(text, "Company %s    %s", session->company.front().data(), session->company.at(1).data());
        label(game,
              casualty_screen_layout::titleCentre - (textWidth(game->font.asFile(), text.data()) / 2),
              casualty_screen_layout::titleTop,
              text.data(),
              palette::light);

        for (int i = 0; (i < 4) && (session->armies.front().cards.at(i) != nullptr); i++)
        {
            text::write(text, "Detachment %d: %s", i + 1, session->armies.front().roster.detachmentCommanders.at(i).data());
            paintText(out,
                      session->view.small_font.asFile(),
                      text.data(),
                      casualty_screen_layout::unitX,
                      casualty_screen_layout::unitTop + (i * casualty_screen_layout::unitPitch),
                      palette::light);
            text::write(text,
                        "Lost %d units - %s.",
                        session->view.casualtyScreen.lost.at(i),
                        session->armies.front().cards.at(i)->name.data());
            paintText(out,
                      session->view.small_font.asFile(),
                      text.data(),
                      casualty_screen_layout::detailX,
                      casualty_screen_layout::detailTop + (i * casualty_screen_layout::unitPitch),
                      palette::white);
        }
    }

    Button * done = &session->view.casualtyScreen.done;
    blit(out,
         &done->art,
         (game->pressed != 0) ? 2 : static_cast<int>(session->view.casualtyScreen.count == 0),
         done->rect.x,
         done->rect.y,
         false);
}

namespace
{

void handleCasualtyScreenCursor(Game * game, Input input, const Rect & rect, bool & dismiss)
{
    if ((input.type == EventType::Move) || (input.type == EventType::Down) || (input.type == EventType::Up))
    {
        game->x = input.x;
        game->y = input.y;
        const bool hit =
            (input.x >= rect.x) && (input.x < rect.x + rect.w) && (input.y >= rect.y) && (input.y < rect.y + rect.h);

        if (input.type == EventType::Down)
        {
            game->pressed = static_cast<int>(hit);
        }

        if (input.type == EventType::Up)
        {
            dismiss = hit && (game->pressed != 0);
            game->pressed = 0;
        }
    }
}

bool finishCasualtyScreen(Game * game, Input input, Session * session)
{
    if ((input.type != EventType::Quit) && (session->campaignRegimentCount != 0) && won(session))
    {
        finishCampaignRegiment(session);
        requestedScenes(game, true);

        if ((session->flags & casualty_screen_layout::reinforced) != 0)
        {
            if ((session->scenes_seen & 2U) == 0U)
            {
                playCinematic(game, "video/Scene2b.smk");
            }

            session->scenes_seen |= 3U;
            session->flags &= ~casualty_screen_layout::reinforced;
        }

        /* Defeating only the mobile guard leaves the fortress in enemy hands. */
        if ((session->enemyRegion == board::fortress) && (session->regions.at(board::fortress).enemy.companies == 0U))
        {
            playCinematic(game, session->noCompanyCommander ? "video/Scene17.smk" : "video/Scene16.smk");
        }
        else if ((((session->flags & session_flag::defence) == 0) || resumeDefence(game)) && openStrategicMap(game, false))
        {
            return true;
        }
    }

    if ((input.type != EventType::Quit) && (session->campaignRegimentCount != 0) && !won(session))
    {
        /* Reserve order and other units' actions survive the return to the map. */
        session->campaignRegimentCount--;
        const auto remaining = std::span{session->campaignRegiments}
                                   .first(session->campaignRegimentCount + 1)
                                   .subspan(session->campaignRegimentIndex);
        std::ranges::move(remaining.subspan(1), remaining.begin());
        remaining.back() = {};

        if (session->campaignRegimentCount != 0)
        {
            selectCampaignRegiment(session, 0);

            if (openStrategicMap(game, false))
            {
                return true;
            }
        }
        else if (session->campaignTurn < casualty_screen_layout::defenceTurn)
        {
            playCinematic(game, "video/Scene18.smk");
        }
    }

    return false;
}

} // namespace

void casualtyScreenInput(Game * game, Input input)
{
    if (game->session.view.casualtyScreen.count != 0)
    {
        selectCompany(*game, input);
    }

    const Rect rect = game->session.view.casualtyScreen.done.rect;
    bool dismiss = (input.type == EventType::Quit) ||
                   ((input.type == EventType::Key) &&
                    ((input.key == 'd') || (input.key == key_code::escape) || (input.key == key_code::enter)));

    handleCasualtyScreenCursor(game, input, rect, dismiss);

    if (dismiss)
    {
        if (input.type != EventType::Quit)
        {
            clickSound(game);
        }

        Session * session = &game->session;

        if ((input.type != EventType::Quit) && ((session->flags & session_flag::opening) != 0) && won(session))
        {
            if ((session->scenes_seen & 1U) == 0U)
            {
                playCinematic(game, "video/Scene2a.smk");
            }

            if (openStrategicMap(game, true))
            {
                return;
            }
        }

        if (finishCasualtyScreen(game, input, session))
        {
            return;
        }

        const int viewer = nextHuman(*session, session->viewer);

        if ((viewer < session->armyCount) && (input.type != EventType::Quit))
        {
            session->view.casualtyScreen.done.art = {};
            session->view.casualtyScreen.background = {};
            session->view.casualtyScreen.banner = {};
            session->view.casualtyScreen = {};
            showCasualtyScreen(game, viewer);
            return;
        }

        const bool quickBattleSetup = (game->session.flags & session_flag::quickBattle) != 0;
        const int armies = session->armyCount;
        endSession(game);

        // The original leaves the first vacant player slot selected.
        if (quickBattleSetup)
        {
            game->session.viewer = armies;
        }

        game->hover = -1;
    }
}
