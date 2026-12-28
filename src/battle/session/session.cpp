#include "battle_view/view.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/map.hpp"
#include "fl/game.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/reader.hpp"
#include "fl/platform/files.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstdio>
#include <cstring>

namespace
{

constexpr int captionBytes = 80;
constexpr int openingRegiment = 0x3f3;
constexpr int tutorialRegiment = 0x411;
constexpr int openingCompanyCommander = 0x3f6;
constexpr int tutorialCompanyCommander = 0x414;
constexpr int viewerArmyLeader = 0x420;
constexpr int opposingArmyLeader = 0x41f;

} // namespace

bool loadSessionResources(Game * g)
{
    Session * session = &g->session;
    Asset resourceFile;

    if (!readAsset(g->root, "spmarine.res", &resourceFile))
    {
        return false;
    }

    std::array<char, captionBytes> text{};
    bool ok = battle_view::loadControls(g, resourceFile.asFile());

    if (ok && !session->restored)
    {
        const Reader names = resource(resourceFile.asFile(), "PreGenStr");
        const bool opening = (session->flags & session_flag::opening) != 0;
        ok = ((session->campaignRegimentCount != 0) ||
              (message(
                   names, opening ? openingRegiment : tutorialRegiment, session->regiment.data(), sizeof session->regiment) &&
               message(names,
                       opening ? openingCompanyCommander : tutorialCompanyCommander,
                       session->company.at(1).data(),
                       sizeof session->company.at(1)))) &&
             message(names,
                     viewerArmyLeader,
                     session->armies.at(session->viewer).armyLeader.data(),
                     sizeof session->armies.front().armyLeader) &&
             message(names,
                     opposingArmyLeader,
                     session->armies.at(nextArmy(*session, session->viewer)).armyLeader.data(),
                     sizeof session->armies.at(1).armyLeader) &&
             message(resource(resourceFile.asFile(), "AnnBriefStr"), 1, text.data(), sizeof text) &&
             (strncmp(text.data(), "%s", 2) == 0);
        strcpy(session->company.front().data(), "1");

        if (ok)
        {
            const auto armyLeader = session->armies.at(session->viewer).armyLeader;
            ok = snprintf(session->view.caption.data(), session->view.caption.size(), "%s%s", armyLeader.data(), &text.at(2)) >=
                 0;
        }
    }

    resourceFile = {};

    if (!ok)
    {
        return false;
    }

    return battle_view::loadArtwork(g);
}

void endSession(Game * game)
{
    Session * s = &game->session;
    /* Leaving deployment releases the heap-backed resources. The last
       session parameters and grid dimensions remain visible at the menu. */
    const int difficulty = s->difficulty;
    const int resourcePoints = s->resourcePoints;
    const int armyType = s->armyType;
    const int flags = static_cast<int>(s->flags & ~session_flag::deployment);
    const int width = s->map.width;
    const int height = s->map.height;
    const int turn = s->turn;
    const int campaignTurn = s->campaignTurn;
    const bool leaveDefence = (game->screen == Screen::Leave) && (binary::masked(flags, session_flag::defence) != 0);
    const bool leaveQuickBattle = (game->screen == Screen::Leave) && (binary::masked(flags, session_flag::quickBattle) != 0);
    const int viewer = s->strategicMap || leaveDefence || leaveQuickBattle ? s->viewer : 0;
    const int currentPlayer = leaveDefence || leaveQuickBattle ? s->currentPlayer : 0;
    const bool retain =
        (game->screen == Screen::Leave) && (binary::masked(flags, session_flag::quickBattle) != 0) && !s->restored;
    bool needsHover =
        s->battle && (s->resumed_loop || s->battleView->refresh_hint || s->battleView->await_hover ||
                      (s->restored && (binary::masked(flags, session_flag::quickBattle) == 0) && (s->battle->lossCount != 0)));

    if (!s->battle && (binary::masked(flags, session_flag::opening) != 0))
    {
        needsHover = true;
    }

    battle_view::finish(game);
    const int lastPending = s->last_pending;
    s->deploy_timer.cancel();
    s->corner_map_timer.cancel();
    freePages(s);
    s->reset(retain);
    s->difficulty = difficulty;
    s->resourcePoints = resourcePoints;
    s->armyType = armyType;
    s->flags = flags;
    s->turn = turn;
    s->campaignTurn = campaignTurn;
    s->viewer = viewer;
    s->currentPlayer = currentPlayer;
    s->last_pending = lastPending;
    s->map.width = width;
    s->map.height = height;
    game->screen = Screen::Menu;
    game->hover = needsHover ? -1 : -2;

    if (binary::masked(flags, session_flag::quickBattle) != 0)
    {
        constexpr int visibleRows = 7;

        for (int i = 0; i < visibleRows; i++)
        {
            const Rect rect = game->buttons.at(i).rect;

            if ((game->x >= rect.x) && (game->x < rect.x + rect.w) && (game->y >= rect.y) && (game->y < rect.y + rect.h))
            {
                game->focus = i;

                if (needsHover)
                {
                    game->hover = i;
                }
            }
        }
    }

    game->notice.front() = 0;
    game->pressed = 0;
}
