#include "battle/weapons/pulse_field.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/timing.hpp"
#include "fl/data.hpp"
#include <array>
#include <cstring>
#include <span>
#include <utility>

namespace
{

constexpr unsigned featureMask = 15U;
constexpr unsigned fieldHeight = 0x20U;
constexpr int effectDelayMs = 750;

} // namespace

bool pulse_field::inField(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (board::terrainKind(cell->terrain) == board::fieldTerrain);
}

/* Overlapping fields keep the earlier snapshot for any cell already marked. Store just the
   two affected terrain components. */
void pulse_field::snapshot(Map * map, Position position, FieldSnapshot & saved, bool save)
{
    for (int i = 0; std::cmp_less(i, game_limits::pulseCells); i++)
    {
        const int x = position.x + (i % 5) - (i / 5);
        const int y = position.y - 2 + (((i / 5) + (i % 5) + static_cast<int>(binary::parity(position.x) == 0)) / 2);
        Cell * cell = mapCell(map, x, y);

        if (cell == nullptr)
        {
            continue;
        }

        if (save && (board::terrainKind(cell->terrain) != board::fieldTerrain))
        {
            saved.terrain.at(i) = board::terrainKind(cell->terrain);
            saved.height.at(i) = cell->feature >> 4U;
        }

        if (!save && (saved.terrain.at(i) != board::fieldTerrain))
        {
            cell->terrain = (cell->terrain & ~board::terrainMask) | saved.terrain.at(i);
            cell->feature = (cell->feature & featureMask) | (static_cast<unsigned>(saved.height.at(i)) << 4U);
        }
    }
}

void pulse_field::markField(Map * map, Position position)
{
    Cell * cell = mapCell(map, position.x, position.y);

    if (cell != nullptr)
    {
        cell->terrain |= board::terrainMask;
    }

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(position, d);
        cell = mapCell(map, tile.x, tile.y);

        if (cell == nullptr)
        {
            continue;
        }

        cell->terrain |= board::terrainMask;
        cell->feature = (cell->feature & featureMask) | fieldHeight;
    }
}

namespace
{

bool tickPulse(BattleGame * game, Pulse * p, int elapsed)
{
    const BattleTiming & timing = game->session.battle->timing;

    if (p->phase == PulsePhase::Detonate)
    {
        pulsa::detonate(game, p);
    }

    if (p->phase == PulsePhase::Drifting)
    {
        vortex::tickDrift(*game, *p, elapsed);
        return true;
    }

    const auto & times = p->vortex ? timing.vortex.at(p->action) : timing.pulse.at(p->action);

    if (p->delay == 0)
    {
        p->delay = times.ms.at(p->frame);
    }
    else
    {
        p->delay -= elapsed;
    }

    while (p->delay <= 0)
    {
        p->frame++;

        if (p->frame < times.count)
        {
            p->delay += times.ms.at(p->frame);
            continue;
        }

        p->frame = 0;

        /* Only the initial transition to continuous playback resets the step clock. */
        if ((p->phase == PulsePhase::Dormant) || (p->phase == PulsePhase::Armed))
        {
            p->delay += times.ms.front();
            continue;
        }

        p->delay = 0;

        if (p->phase == PulsePhase::Expiring)
        {
            return false;
        }

        if (p->vortex && (p->phase == PulsePhase::Touchdown))
        {
            vortex::resolve(*game, *p);
        }
        else if (p->phase == PulsePhase::Touchdown)
        {
            p->phase = PulsePhase::Detonate;
        }
        else if (p->phase == PulsePhase::Expanding)
        {
            if (!pulsa::finishExpanding(game, p))
            {
                return false;
            }
        }
        else
        {
            p->phase = PulsePhase::Dormant;
            p->delay = times.ms.front();
        }

        break;
    }

    return true;
}

/* The callback runs on the unit, after the newer effect sprites. */
void tickPush(BattleGame * game, int index, int elapsed)
{
    Battle * battle = game->session.battle.get();
    Unit * unit = &game->session.units.at(index);
    Push * push = &battle->pushes.at(index);

    if (push->weapon == nullptr)
    {
        return;
    }

    if (!unit->detached)
    {
        if (push->pause > 0)
        {
            push->pause -= elapsed;
            return;
        }

        Projectile * motion = &push->motion;

        if (!motion->dropping)
        {
            motion->dropping = true;

            for (int j = 0; j < board::squadMembers; j++)
            {
                motion->drop_delay.at(j) = 1;
            }

            return;
        }

        if (advanceDrop(unit, motion, elapsed))
        {
            return;
        }

        landPush(game, unit, push);
    }

    push->weapon = nullptr;
    battle->push_count--;
}

} // namespace

void advancePulses(BattleGame * game, int elapsed)
{
    Battle * battle = game->session.battle.get();
    bool active = false;

    for (int i = battle->pulse_count - 1; i >= 0; i--)
    {
        Pulse * p = &battle->pulses.at(i);

        if (!tickPulse(game, p, elapsed))
        {
            battle->pulse_count--;
            const auto rest = std::span{battle->pulses}.subspan(i + 1, battle->pulse_count - i);
            memmove(p, rest.data(), rest.size_bytes());
        }
        else if (p->phase < PulsePhase::Dormant)
        {
            active = true;
        }
    }

    if (battle->push_count != 0)
    {
        for (int i = game->session.count - 1; i >= 0; i--)
        {
            tickPush(game, i, elapsed);
        }
    }

    if (battle->effect_busy && !active && (battle->push_count == 0))
    {
        battle->effect_busy = false;
        battle->last_effect = game->now;
    }
}

/* Only the incoming owner's effects are armed. Start at most one on each slow poll, using
   unscaled time between completions. */
void pollPulses(BattleGame * game)
{
    MatchState * session = &game->session;
    Battle * battle = session->battle.get();

    if (battle->effect_busy || (game->now - battle->last_effect < effectDelayMs))
    {
        return;
    }

    for (int i = 0; i < battle->pulse_count; i++)
    {
        Pulse * p = &battle->pulses.at(i);

        if (p->phase != PulsePhase::Armed)
        {
            continue;
        }

        game->events(battle_event::CellActed{.cell = p->center});
        battle->effect_busy = true;
        p->phase = PulsePhase::Touchdown;
        /* Arming does not pause the sprite. Reissuing the Pulsa pose at the same anchor
           clears the delay but retains the next SET step. Vortex changes altitude. */
        const int next = p->frame + 1;
        const bool resume = !p->vortex && (p->action == 0) && (p->delay != 0) && (next < battle->timing.pulse.front().count);
        p->frame = resume ? next : 0;
        p->delay = 0;
        p->action = static_cast<int>(p->vortex);
        return;
    }

    battle->phase.finishFields();

    if (battle->phase.is(Phase::Withdrawing))
    {
        battle->no_selection = true;
    }
    else if (!battle->no_selection)
    {
        const Position pos = session->units.at(session->selected).position;
        game->events(battle_event::CellActed{.cell = pos});
    }
}
