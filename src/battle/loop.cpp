#include "battle/loop.hpp"
#include "battle/animation.hpp"
#include "battle/view.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include <array>
#include <bit>
#include <cstdint>

namespace
{

enum class PhaseResult : uint8_t
{
    Continue,
    Stop,
    Handover,
    Vanquished,
};

PhaseResult dispatchPhase(Game * game)
{
    Battle * battle = game->session.battle.get();

    const int bankAction =
        static_cast<int>(static_cast<unsigned>(field_action::firstBank) << (4U * static_cast<unsigned>(battle->bank)));

    if (battle->pending == bankAction)
    {
        battle->pending = field_action::idle;

        if (battle->cell_order)
        {
            fireCell(game, battle->area_focus);
        }
        else
        {
            fireSelected(game, "battle_dispatch:1");
        }

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::turnEffects)
    {
        pollPulses(game);

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::withdraw)
    {
        withdrawUnits(game);

        return PhaseResult::Continue;
    }

    if ((battle->pending == field_action::moving) || (battle->pending == field_action::turnToContact))
    {
        pollRoutes(game);

        return PhaseResult::Continue;
    }

    if (battle->pending == field_action::handover)
    {
        if ((game->session.review == 0) || isHuman(game->session, game->session.turn))
        {
            return PhaseResult::Handover;
        }

        playerDialog(game);
        return PhaseResult::Stop;
    }

    if (isHuman(game->session, game->session.turn) || (battle->pending != field_action::idle) || battle->thinking)
    {
        return PhaseResult::Continue;
    }

    battle->thinking = true;
    aiOrder(game);

    if (!game->session.battle)
    {
        return PhaseResult::Stop;
    }

    battle->thinking = false;

    if (game->screen == Screen::Vanquished)
    {
        game->screen = Screen::Battle;
        return PhaseResult::Vanquished;
    }

    return PhaseResult::Stop;
}

void releaseContact(Game * game)
{
    Battle * battle = game->session.battle.get();
    BattleView & view = *game->session.battleView;
    releaseMisses(battle);
    const bool complete = battle->pending == field_action::complete;

    if ((battle->pending == field_action::moving) && (game->session.turn == game->session.owner))
    {
        /* Contact ends before the slow route poll, so the departing unit gets no new entering
           marker. */
        battle->marker_time = marker_state::markerAbsent;
        battle->route_preview = true;
        view.refresh_hint = true;

        /* Existing drive callbacks continue chaining
           until the next turn needs a phase poll. */
        for (int i = 0; i < game->session.count; i++)
        {
            Route * r = &game->session.units.at(i).route;

            if (r->active && !r->turning)
            {
                r->independent = battle->finishing_step = true;
                view.await_hover = true;
            }
        }
    }

    battle->pending = field_action::idle;
    const bool reacting = battle->reacting;
    battle->reacting = false;

    if (complete || reacting || !snapFire(game, &game->session.units.at(game->session.selected)))
    {
        const Session * session = &game->session;

        if (session->turn != session->owner)
        {
            battle->no_selection = true;
        }
        else if ((complete || reacting) && !battle->no_selection && session->units.at(session->selected).detached)
        {
            /* Sequential play restarts at the first eligible local unit. */
            battle->no_selection = true;
            battle_view::cycleSelection(game, -1);

            if (battle->no_selection)
            {
                advancePlayer(game);
            }
            else
            {
                view.refresh_hint = true;
            }
        }
    }
}

} // namespace

void expireDelay(Game * game)
{
    Battle * battle = game->session.battle.get();
    battle->delay = 0;
    bool contact = false;

    for (int i = battle->volley_start; i < battle->shot_count; i++)
    {
        if ((battle->shots.at(i).result != combat::ImpactResult::None) || (battle->shots.at(i).area != 0) ||
            battle->shots.at(i).lift)
        {
            contact = true;
        }
    }

    if ((battle->pending == field_action::followContact) && (battle->volley_start < battle->shot_count) &&
        (battle->shots.at(battle->volley_start).target >= 0))
    {
        battle_view::follow(
            game, &game->session.units.at(battle->shots.at(battle->volley_start).target), battle_view::Framing::UnitOnly);
    }

    if (battle->pending == field_action::focusCell)
    {
        battle_view::focus(game, battle->area_focus);
        battle->pending = field_action::pause;
        constexpr int focusDelayMs = 10000;
        battle->delay = focusDelayMs;
    }
    else if ((battle->pending == field_action::followContact) && contact)
    {
        battle->pending = field_action::waitUnit;
    }
    else
    {
        releaseContact(game);
    }
}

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

        if ((game->screen == Screen::Battle) && (game->session.turn == game->session.owner) &&
            (view.await_hover || view.combat_hover || view.rejectedOrderHint))
        {
            if (view.combat_hover && (battle->pending != 0))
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
    PhaseResult modal = PhaseResult::Continue;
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
        else if (timer == &battle->phase)
        {
            modal = dispatchPhase(game);

            if (modal == PhaseResult::Stop)
            {
                return true;
            }

            // The phase timer was just reset at this tick. A modal transition
            // drains the remaining callbacks and hover before opening its prompt.
            if (modal != PhaseResult::Continue)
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

    if (modal == PhaseResult::Handover)
    {
        playerDialog(game);
        return true;
    }

    if (modal == PhaseResult::Vanquished)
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

    if ((game->screen != Screen::Deploy) && (game->screen != Screen::Quick) && (game->screen != Screen::Roster))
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
        battle.phase.postpone(dropped);
        battle.last_effect += dropped;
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

/* Detachment and movement scoring can deliver up to four events per pump. Only a
   free-running clock advances during nested polls. */
void serviceEvents(Game * game)
{
    for (int i = 0; i < 4; i++)
    {
        if (!pollOnce(game, (game->pollClock != nullptr) ? game->pollClock() : game->now))
        {
            break;
        }
    }
}
