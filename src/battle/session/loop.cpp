#include "battle/session/animation.hpp"
#include "battle_view/view.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include <bit>
#include <cstdint>

namespace
{

bool pollHover(Game * game, uint32_t now)
{
    constexpr uint32_t elapsedMask = 0x7fffffffU;
    constexpr uint32_t hoverIntervalMs = 32;
    const Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;

    /* After more than 32 ms of idle time, synthesize a hover. Nested event pumps continue on
       hover. */
    if (((now - game->hover_tick) & elapsedMask) > hoverIntervalMs)
    {
        game->hover_tick = now;

        if ((game->screen == Screen::Battle) && (game->session.currentPlayer == game->session.viewer) &&
            (view.await_hover || view.combat_hover || view.rejectedOrderHint))
        {
            if (view.combat_hover && !battle->activity.idle())
            {
                battle_view::resetHoverOutsidePanel(game);

                constexpr int busyPointer = 9;
                game->session.pointer = busyPointer;
            }
            else if (view.combat_hover && view.repaint)
            {
                /* A stepped clock can pan and finish the whole shot
                   before presentation. Pick from the new viewport. */
                view.refresh_hint = true;
                view.combat_hover = view.await_hover = false;
            }
            else
            {
                battle_view::idleHover(game);
            }
        }

        map_input::scrollAtEdge(*game);
        return true;
    }

    return false;
}

bool pollBattle(Game * game, uint32_t now, bool single)
{
    const Battle * battle = game->session.battle.get();
    BattleActivityResult modal = BattleActivityResult::Continue;
    int32_t elapsed{};

    while (const Timer * timer = game->timers.due(now, elapsed))
    {
        if (timer == &battle->music)
        {
            battle_sound::advancePlaylist(*game, elapsed);
        }
        else if (timer == &battle->animation)
        {
            tickAnimation(game, now, elapsed);

            if (!game->session.battle)
            {
                return true;
            }
        }
        else if (timer == &battle->activityTimer)
        {
            modal = dispatchActivity(*game);

            if (modal == BattleActivityResult::Vanquished)
            {
                game->screen = Screen::Battle;
            }

            if (modal == BattleActivityResult::Stop)
            {
                return true;
            }

            // The activity timer was just reset at this tick. A modal transition
            // drains the remaining callbacks and hover before opening its prompt.
            if (modal != BattleActivityResult::Continue)
            {
                single = false;
            }
        }

        if (single)
        {
            return true;
        }
    }

    const bool hovered = pollHover(game, now);

    if ((modal == BattleActivityResult::Decide) && battle->activity.idle())
    {
        modal = giveAiOrder(*game);

        if (modal == BattleActivityResult::Stop)
        {
            return true;
        }
    }

    if (modal == BattleActivityResult::Handover)
    {
        announcePhase(*game);
        return true;
    }

    if (modal == BattleActivityResult::Vanquished)
    {
        game->screen = Screen::Vanquished;
        return true;
    }

    return hovered;
}

bool pollTimers(Game * game, uint32_t now, bool single)
{
    game->now = now;
    battle_view::repeatScroll(*game);

    if ((game->screen == Screen::Battle) || game->picker.owners)
    {
        return pollBattle(game, now, single);
    }

    if ((game->screen == Screen::StrategicMap) || (game->screen == Screen::Deploy))
    {
        pollHover(game, now);
    }

    if ((game->screen != Screen::Deploy) && (game->screen != Screen::QuickBattle) && (game->screen != Screen::CompanyScreen))
    {
        return false;
    }

    int32_t elapsed{};
    const Timer * timer = game->timers.due(now, elapsed);

    if (timer == &game->session.deploy_timer)
    {
        tickDeployment(game->session, elapsed);
    }

    return timer != nullptr;
}

bool isBattleRunning(const Game & game)
{
    return game.session.battle && ((game.screen == Screen::Battle) || game.picker.owners) &&
           game.session.battle->animation.isScheduled();
}

void limitBacklog(Battle & battle, uint32_t now)
{
    constexpr uint32_t maxBacklogMs = 250;
    const uint32_t backlog = now - battle.animation.start();

    if (backlog > maxBacklogMs)
    {
        const uint32_t dropped = backlog - maxBacklogMs;
        battle.animation.postpone(dropped);
        battle.activityTimer.postpone(dropped);
        battle.lastEffect += dropped;
    }
}

} // namespace

/* A battle advances in equal steps. Shots that land in the same step resolve in a fixed order,
   so with longer steps a stutter would change the result. */
void pollGame(Game * game, uint32_t now)
{
    if (!isBattleRunning(*game))
    {
        pollTimers(game, now, false);
        return;
    }

    limitBacklog(*game->session.battle, now);

    while (isBattleRunning(*game))
    {
        const Timer & animation = game->session.battle->animation;
        const uint32_t next = animation.start() + static_cast<uint32_t>(animation.period());

        if (std::bit_cast<int32_t>(now - next) < 0)
        {
            return;
        }

        pollTimers(game, next, false);
    }
}

/* With the foreground clock gate held open, each callback advances time.
   A stepped clock instead drains every ready callback at a fixed instant. */
bool pollOnce(Game * game, uint32_t now)
{
    return pollTimers(game, now, true);
}
