#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include <array>
#include <cstdio>
#include <cstring>

namespace training_rules
{

constexpr int captionBytes = 80;
constexpr int openingRegiment = 0x3f3;
constexpr int trainingRegiment = 0x411;
constexpr int openingLeader = 0x3f6;
constexpr int trainingLeader = 0x414;
constexpr int enemyLeader = 0x420;
constexpr int enemyRegiment = 0x41f;
constexpr int visibleRows = 7;

} // namespace training_rules

bool trainingResources(Game * g)
{
    Session * session = &g->session;
    Asset res;

    if (!readAsset(g->root, "spmarine.res", &res))
    {
        return false;
    }

    std::array<char, training_rules::captionBytes> text{};
    bool ok = battle_view::loadControls(g, res.asFile());

    if (ok && !session->restored)
    {
        const Reader names = resource(res.asFile(), "PreGenStr");
        const bool opening = (session->flags & match_flag::opening) != 0;
        ok = ((session->force_count != 0) ||
              (message(names,
                       opening ? training_rules::openingRegiment : training_rules::trainingRegiment,
                       session->regiment.data(),
                       sizeof session->regiment) &&
               message(names,
                       opening ? training_rules::openingLeader : training_rules::trainingLeader,
                       session->company.at(1).data(),
                       sizeof session->company.at(1)))) &&
             message(names,
                     training_rules::enemyLeader,
                     session->armies.at(session->owner).commander.data(),
                     sizeof session->armies.front().commander) &&
             message(names,
                     training_rules::enemyRegiment,
                     session->armies.at(nextArmy(*session, session->owner)).commander.data(),
                     sizeof session->armies.at(1).commander) &&
             message(resource(res.asFile(), "AnnBriefStr"), 1, text.data(), sizeof text) &&
             (strncmp(text.data(), "%s", 2) == 0);
        strcpy(session->company.front().data(), "1");

        if (ok)
        {
            const auto commander = session->armies.at(session->owner).commander;
            ok = snprintf(session->caption.data(), session->caption.size(), "%s%s", commander.data(), &text.at(2)) >= 0;
        }
    }

    res = {};

    if (!ok)
    {
        return false;
    }

    return battle_view::loadArtwork(g);
}

void endTraining(Game * game)
{
    Session * s = &game->session;
    /* Leaving deployment releases the heap-backed resources. The last
       session parameters and grid dimensions remain visible at the menu. */
    const int difficulty = s->difficulty;
    const int budget = s->budget;
    const int side = s->side;
    const int flags = static_cast<int>(s->flags & ~match_flag::deployment);
    const int width = s->map.width;
    const int height = s->map.height;
    const int round = s->round;
    const int stage = s->stage;
    const bool leaveDefense = (game->screen == Screen::Leave) && (binary::masked(flags, match_flag::defense) != 0);
    const bool leaveQuick = (game->screen == Screen::Leave) && (binary::masked(flags, match_flag::quickBattle) != 0);
    const int viewer = s->strategicMap || leaveDefense || leaveQuick ? s->owner : 0;
    const int phase = leaveDefense || leaveQuick ? s->turn : 0;
    const bool retain =
        (game->screen == Screen::Leave) && (binary::masked(flags, match_flag::quickBattle) != 0) && !s->restored;
    bool needsHover =
        s->battle && (s->resumed_loop || s->battle->refresh_hint || s->battle->await_hover ||
                      (s->restored && (binary::masked(flags, match_flag::quickBattle) == 0) && (s->battle->fallen_count != 0)));

    if (!s->battle && (binary::masked(flags, match_flag::opening) != 0))
    {
        needsHover = true;
    }

    battle_view::finish(game);
    const int lastPending = s->last_pending;
    s->deploy_timer.cancel();
    s->overview_timer.cancel();
    freePages(s);
    s->reset(retain);
    s->difficulty = difficulty;
    s->budget = budget;
    s->side = side;
    s->flags = flags;
    s->round = round;
    s->stage = stage;
    s->owner = viewer;
    s->turn = phase;
    s->last_pending = lastPending;
    s->map.width = width;
    s->map.height = height;
    game->screen = Screen::Menu;
    game->hover = needsHover ? -1 : -2;

    if (binary::masked(flags, match_flag::quickBattle) != 0)
    {
        for (int i = 0; i < training_rules::visibleRows; i++)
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
