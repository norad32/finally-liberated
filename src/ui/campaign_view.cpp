#include "campaign/map_layout.hpp"
#include "campaign/view.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/buffer.hpp"
#include "fl/campaign/strategic_map.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/media/cinematic.hpp"
#include "fl/surface.hpp"
#include "fl/text.hpp"
#include "fl/ui/button.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace strategic_map_rules
{

constexpr int articleBottom = 54;
constexpr int lineHeight = 12;
constexpr int articleLeft = 10;
constexpr int articleRight = 550;
constexpr int articleInset = 6;
constexpr int articleWidth = 544;
constexpr int articleHeight = 48;
constexpr int firstBaseline = 14;
constexpr int defaultIcon = 7;
constexpr int rewardTint = 0xc0;
constexpr int captionLeft = 8;
constexpr int captionTop = 63;
constexpr int captionWidth = 542;
constexpr int statusLeft = 50;
constexpr int statusTop = 437;
constexpr int statusWidth = 393;
constexpr int statusHeight = 15;
constexpr int statusBaseline = 441;
constexpr int actionLeft = 177;
constexpr int regionLeft = 247;
constexpr int countCentre = 25;
constexpr int countY = 459;
constexpr int selectedTint = 0x6000;
constexpr int normalTint = 0x1800;
constexpr int enemyTint = 0x300;

} // namespace strategic_map_rules

namespace
{

void marker(const Game * game, const Region * region, int icon, int edge, int offset)
{
    StrategicMap * strategicMap = game->session.strategicMap.get();

    if ((region->x < 0) || (region->x >= strategic_map_layout::mapWidth) || (region->y < 0) ||
        (region->y >= strategic_map_layout::mapHeight))
    {
        return;
    }

    const int left = strategicMap->x + ((region->x + offset) * strategicMap->width / strategic_map_layout::mapWidth);
    const int top = strategicMap->y + (region->y * strategicMap->height / strategic_map_layout::mapHeight);
    constexpr int iconSide = 20;
    constexpr size_t iconArea = static_cast<size_t>(iconSide) * iconSide;
    const int w = strategicMap->width * iconSide / strategic_map_layout::mapWidth;
    const int h = strategicMap->height * iconSide / strategic_map_layout::mapHeight;

    if ((icon < 0) || (icon >= game->card_icons.height / iconSide))
    {
        return;
    }

    const auto pixels = game->card_icons.view().subspan(iconArea * icon, iconArea);

    for (int y = 0; y <= h; y++)
    {
        if (static_cast<unsigned>(y + top) >= strategic_map_layout::viewHeight)
        {
            continue;
        }

        for (int x = 0; x < w; x++)
        {
            if (static_cast<unsigned>(x + left) >= canvas::width)
            {
                continue;
            }

            uint16_t * destination = &strategicMap->scaled.at(y + top).at(x + left);

            if ((edge != 0) && ((x == 0) || (y == 0) || (x == w - 1) || (y == h)))
            {
                *destination = colour565(edge);
            }
            else if (y < h)
            {
                *destination = storage::at(pixels, ((y * iconSide / h) * iconSide) + (x * iconSide / w));
            }
        }
    }
}

void drawArticle(Game * game, const StrategicMap * strategicMap, int & x, int & y, bool & highlight, int part)
{
    const auto article = std::span{strategicMap->article.bytes, strategicMap->article.size};
    const size_t size = (part != 0) ? strategicMap->article.size : strlen(strategicMap->heading.data());

    for (size_t i = 0; (i < size) && (y < strategic_map_rules::articleBottom); i++)
    {
        const unsigned char ch =
            (part != 0) ? storage::at(article, i) : static_cast<unsigned char>(strategicMap->heading.at(i));

        if (ch == '\r')
        {
            continue;
        }

        if (ch == '\n')
        {
            y += strategic_map_rules::lineHeight;
            x = strategic_map_rules::articleLeft;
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

        if (x < strategic_map_rules::articleRight)
        {
            x += briefLetter(&game->surface,
                             game->session.view.small_font.asFile(),
                             ch,
                             x,
                             y,
                             highlight ? palette::light : palette::white,
                             0);
        }
    }

    x = strategic_map_rules::articleLeft;
    y += strategic_map_rules::lineHeight;
}

void briefing(Game * game, const StrategicMap * strategicMap)
{
    fill(&game->surface,
         Rect{
             .x = strategic_map_rules::articleInset,
             .y = strategic_map_rules::articleInset,
             .w = strategic_map_rules::articleWidth,
             .h = strategic_map_rules::articleHeight,
         },
         palette::paper);
    int x = strategic_map_rules::articleLeft;
    int y = strategic_map_rules::firstBaseline;
    bool highlight = false;

    for (int part = 0; part < 2; part++)
    {
        drawArticle(game, strategicMap, x, y, highlight, part);
    }
}

} // namespace

namespace
{

void drawRewards(Game * game, const Session * session, int j)
{
    for (int i = 0; i < board::directions; i++)
    {
        const int region = binary::signExtend(session->regions.at(j).neighbours.at(i));

        if (static_cast<unsigned>(region) >= map_limits::regionCount)
        {
            continue;
        }

        const Region * other = &session->regions.at(region);

        if ((other->enemy.detachmentCount == 0) || ((game->screen == Screen::StrategicMapAttack) && !other->mobile.empty()))
        {
            continue;
        }

        const DetachmentCard * last =
            findDetachmentCard(&game->catalogue, other->enemy.keys.at(other->enemy.detachmentCount - 1));

        if (last != nullptr)
        {
            marker(game,
                   other,
                   (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                   strategic_map_rules::rewardTint,
                   0);
        }

        if (!other->mobile.empty())
        {
            last = findDetachmentCard(&game->catalogue, other->mobileCardKey);

            if (last != nullptr)
            {
                marker(game,
                       other,
                       (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                       strategic_map_rules::rewardTint,
                       -strategic_map_rules::iconOverlap);
            }
        }
    }
}

void drawStrategicMapControls(Game * game,
                              const Session * session,
                              StrategicMap * a,
                              Surface * out,
                              int selected,
                              const CampaignRegiment * campaignRegiment,
                              const Region * home)
{
    for (int i = 0; i < strategic_map_rules::buttonCount; i++)
    {
        const Button * button = &a->controls.at(i);
        const bool disabled = ((button->command == 100) && !a->back_enabled) ||
                              ((button->command == 101) && (selected + 1 >= session->campaignRegimentCount));
        const bool focused = (game->screen == Screen::StrategicMap) && (a->focus == button->command);
        const int state = game->pressed == button->command ? 2 : static_cast<int>(focused);
        const int frame = disabled ? 3 : state;
        blit(out, &button->art, frame, button->rect.x, button->rect.y, true);
    }

    std::array<char, game_limits::messageBytes> text{};

    if (a->briefing)
    {
        briefing(game, a);
    }

    if (!a->clear_hint && message(resource(a->strings.asFile(), "StratMapStr"), a->hover, text.data(), sizeof text))
    {
        fill(out,
             Rect{
                 .x = strategic_map_rules::captionLeft,
                 .y = strategic_map_rules::captionTop,
                 .w = strategic_map_rules::captionWidth,
                 .h = art::fontHeight(game->font),
             },
             palette::paper);
        paintText(out,
                  game->font.asFile(),
                  text.data(),
                  strategic_map_rules::captionLeft,
                  strategic_map_rules::captionTop,
                  palette::light);
    }

    fill(out,
         Rect{
             .x = strategic_map_rules::statusLeft,
             .y = strategic_map_rules::statusTop,
             .w = strategic_map_rules::statusWidth,
             .h = strategic_map_rules::statusHeight,
         },
         palette::paper);
    const int ink = (a->actions != 0) ? 0x738e : 0x39c7;
    paintText(out,
              session->view.small_font.asFile(),
              campaignRegiment->name.data(),
              strategic_map_rules::companyLeft,
              strategic_map_rules::statusBaseline,
              ink);
    paintText(out,
              session->view.small_font.asFile(),
              a->status.at(static_cast<size_t>(a->actions == 0)).data(),
              strategic_map_rules::actionLeft,
              strategic_map_rules::statusBaseline,
              ink);
    paintText(out,
              session->view.small_font.asFile(),
              home->label.data(),
              strategic_map_rules::regionLeft,
              strategic_map_rules::statusBaseline,
              ink);
    text::write(text, "%d", game->screen == Screen::StrategicMapAttack ? a->previousResourcePoints : session->resourcePoints);
    paintText(out,
              game->font.asFile(),
              text.data(),
              strategic_map_rules::countCentre - (textWidth(game->font.asFile(), text.data()) / 2),
              strategic_map_rules::countY,
              palette::white);
    Image icons = game->unit_icons.asImage();
    icons.frames = icons.height / strategic_map_rules::iconWidth;
    icons.height = strategic_map_rules::iconWidth;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const int left = 57 + (99 * (i / 4)) + (21 * (i % 4));
        fill(out,
             Rect{
                 .x = left,
                 .y = strategic_map_rules::companyTop,
                 .w = strategic_map_rules::iconWidth,
                 .h = strategic_map_rules::iconWidth,
             },
             palette::paper);
    }

    for (int i = 0; (i < board::detachmentSlots) && (campaignRegiment->cards.at(i) != nullptr); i++)
    {
        const int left = 57 + (99 * campaignRegiment->company.at(i)) + (21 * (campaignRegiment->detachmentSlots.at(i) - 1));
        blit(out,
             &icons,
             art::iconIndex(campaignRegiment->cards.at(i)->unitTypes.front()->icon),
             left,
             strategic_map_rules::companyTop,
             true);
    }

    if ((game->screen == Screen::StrategicMapExit) || (game->screen == Screen::StrategicMapTurn))
    {
        drawPrompt(game, (game->screen == Screen::StrategicMapExit ? a->leave : a->campaignTurnPrompt).data());
    }

    if ((game->screen == Screen::StrategicMapAttack) || (game->screen == Screen::StrategicMapOrders) ||
        (game->screen == Screen::StrategicMapDone))
    {
        drawPrompt(game, session->view.caption.data());
    }
}

} // namespace

void drawStrategicMap(Game * game)
{
    const Session * session = &game->session;
    StrategicMap * a = session->strategicMap.get();
    Surface * out = &game->surface;
    blit(out, &a->background, 0, 0, 0, false);

    for (int y = 0; y < strategic_map_layout::viewHeight; y++)
    {
        const int row = (y - a->y) * strategic_map_layout::mapHeight / a->height;

        for (int x = 0; x < canvas::width; x++)
        {
            a->scaled.at(y).at(x) =
                a->work.at((row * strategic_map_layout::mapWidth) + ((x - a->x) * strategic_map_layout::mapWidth / a->width));
        }
    }

    /* Refresh regiment zero before paying income. The attack prompt still covers that view
       after the defender is selected. */
    const int selected = game->screen == Screen::StrategicMapAttack ? 0 : session->campaignRegimentIndex;
    const CampaignRegiment * campaignRegiment = &session->campaignRegiments.at(selected);
    const Region * home = &session->regions.at(campaignRegiment->roster.region);
    std::array<int, map_limits::regionCount> offsets = {};

    for (int j = 0; j < session->campaignRegimentCount; j++)
    {
        const int i = a->marker_order.at(j);
        const int region = session->campaignRegiments.at(i).roster.region;
        marker(game,
               &session->regions.at(region),
               0,
               i == selected ? strategic_map_rules::selectedTint : strategic_map_rules::normalTint,
               offsets.at(region));
        offsets.at(region) -= strategic_map_rules::iconOverlap;
    }

    /* Each occupied region reveals its own neighbours, independently
       of the selected regiment's movement shading. */
    for (int j = 0; j < map_limits::regionCount; j++)
    {
        if (offsets.at(j) == 0)
        {
            continue;
        }

        drawRewards(game, session, j);
    }

    /* Show mobile armies even beyond neighbouring regions. The counterattack prompt still
       covers the previous Strategic Map. */
    for (int i = 0; (i < strategic_map_rules::regionLimit) && (game->screen != Screen::StrategicMapAttack); i++)
    {
        const Region * r = &session->regions.at(i);

        if (r->mobile.empty())
        {
            continue;
        }

        const DetachmentCard * last = findDetachmentCard(&game->catalogue, r->mobileCardKey);

        if (last != nullptr)
        {
            marker(game,
                   r,
                   (last->icons.at(1) != 0U) ? art::iconIndex(last->icons.at(1)) : strategic_map_rules::defaultIcon,
                   strategic_map_rules::enemyTint,
                   offsets.at(i));
        }
    }

    memcpy(&out->pixels.at(strategic_map_layout::top), a->scaled.data(), sizeof a->scaled);

    drawStrategicMapControls(game, session, a, out, selected, campaignRegiment, home);
}

namespace campaign_view
{

bool loadControls(const char * root, StrategicMap * strategicMap, Reader & dialog)
{
    for (int i = 0; i < strategic_map_rules::buttonCount; i++)
    {
        if (!readButton(&strategicMap->controls.at(i), root, &dialog))
        {
            return false;
        }
    }

    return true;
}

bool prepareNotice(Game * game)
{
    if (!layoutPrompt(game, game->session.view.caption.data()))
    {
        return false;
    }

    game->answers.front().rect.x = (canvas::width - game->answers.front().rect.w) / 2;
    return true;
}

void offerOrders(Game * game, StrategicMap * strategicMap, int region)
{
    if (!layoutPrompt(game, game->session.view.caption.data()))
    {
        return;
    }

    for (int i = 0; i < 2; i++)
    {
        strategicMap->arrows.at(i).mirror(
            game->answers.at(i), game->answers.at(1 - i).rect, strategicMap->controls.at(1 - i).art.asImage());
    }

    strategicMap->attack_target = region;
    game->focus = game->pressed = 0;
    game->screen = Screen::StrategicMapOrders;
}

void confirmExit(Game * game)
{
    if (layoutPrompt(game, game->session.strategicMap->leave.data()))
    {
        game->screen = Screen::StrategicMapExit;
    }
}

void confirmCampaignTurn(Game * game)
{
    if (layoutPrompt(game, game->session.strategicMap->campaignTurnPrompt.data()))
    {
        game->screen = Screen::StrategicMapTurn;
    }
}

void openCompany(Game * game, int index)
{
    if (!editCompany(game, index))
    {
        strcpy(game->notice.data(), "Cannot open the company editor.");
    }
}

void openOptions(Game * game)
{
    game->setup.parent = Screen::StrategicMap;
    game->pressed = 0;
    openSetup(game, Screen::Campaign);
}

void openCodex(Game * game)
{
    codex::openFromMap(*game, nullptr);
}

void openSaveSlots(Game * game, bool saving)
{
    game->session.strategicMap->briefing = true;
    openPicker(game, saving);
}

void playScene(Game * game, const char * path)
{
    playCinematic(game, path);
}

} // namespace campaign_view
