#include "battle/weapons/pulse_field.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/phase.hpp"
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

bool weapon::inPulse(const Map & map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (board::terrainKind(cell->terrain) == board::fieldTerrain);
}

/* Overlapping fields keep the earlier snapshot for any cell already marked. Store just the
   two affected terrain components. */
void weapon::snapshot(Map & map, Position position, FieldSnapshot & saved, bool save)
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

void weapon::markPulse(Map & map, Position position)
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

bool tickPulse(BattleGame & game, Pulse & pulse, int elapsed)
{
    const BattleTiming & timing = game.battlefield.battle->timing;

    if (pulse.phase == PulsePhase::Detonate)
    {
        weapon::detonatePulsa(game, pulse);
    }

    if (pulse.phase == PulsePhase::Drifting)
    {
        weapon::tickVortexDrift(game, pulse, elapsed);
        return true;
    }

    const auto & times = pulse.vortex ? timing.vortex.at(pulse.action) : timing.pulse.at(pulse.action);

    if (pulse.delay == 0)
    {
        pulse.delay = times.ms.at(pulse.frame);
    }
    else
    {
        pulse.delay -= elapsed;
    }

    while (pulse.delay <= 0)
    {
        pulse.frame++;

        if (pulse.frame < times.count)
        {
            pulse.delay += times.ms.at(pulse.frame);
            continue;
        }

        pulse.frame = 0;

        /* Only the initial transition to continuous playback resets the step clock. */
        if ((pulse.phase == PulsePhase::Dormant) || (pulse.phase == PulsePhase::Armed))
        {
            pulse.delay += times.ms.front();
            continue;
        }

        pulse.delay = 0;

        if (pulse.phase == PulsePhase::Expiring)
        {
            return false;
        }

        if (pulse.vortex && (pulse.phase == PulsePhase::Touchdown))
        {
            weapon::resolveVortex(game, pulse);
        }
        else if (pulse.phase == PulsePhase::Touchdown)
        {
            pulse.phase = PulsePhase::Detonate;
        }
        else if (pulse.phase == PulsePhase::Expanding)
        {
            if (!weapon::finishExpandingPulsa(game, pulse))
            {
                return false;
            }
        }
        else
        {
            pulse.phase = PulsePhase::Dormant;
            pulse.delay = times.ms.front();
        }

        break;
    }

    return true;
}

/* The callback runs on the unit, after the newer effect sprites. */
void tickPush(BattleGame & game, int index, int elapsed)
{
    Battle * battle = game.battlefield.battle.get();
    Unit & unit = game.battlefield.units.at(index);
    Push & push = battle->pushes.at(index);

    if (push.weapon == nullptr)
    {
        return;
    }

    if (!unit.detached)
    {
        if (push.pause > 0)
        {
            push.pause -= elapsed;
            return;
        }

        Projectile & motion = push.motion;

        if (!motion.dropping)
        {
            motion.dropping = true;

            for (int j = 0; j < board::squadMembers; j++)
            {
                motion.dropDelay.at(j) = 1;
            }

            return;
        }

        if (advanceDrop(unit, motion, elapsed))
        {
            return;
        }

        landPush(game, unit, push);
    }

    push.weapon = nullptr;
    battle->pushCount--;
}

} // namespace

void advancePulses(BattleGame & game, int elapsed)
{
    Battle * battle = game.battlefield.battle.get();
    bool active = false;

    for (int i = battle->pulseCount - 1; i >= 0; i--)
    {
        Pulse & pulse = battle->pulses.at(i);

        if (!tickPulse(game, pulse, elapsed))
        {
            battle->pulseCount--;
            const auto rest = std::span{battle->pulses}.subspan(i + 1, battle->pulseCount - i);
            memmove(&pulse, rest.data(), rest.size_bytes());
        }
        else if (pulse.phase < PulsePhase::Dormant)
        {
            active = true;
        }
    }

    if (battle->pushCount != 0)
    {
        for (int i = game.battlefield.count - 1; i >= 0; i--)
        {
            tickPush(game, i, elapsed);
        }
    }

    if (battle->effectBusy && !active && (battle->pushCount == 0))
    {
        battle->effectBusy = false;
        battle->lastEffect = game.now;
    }
}

/* Only the effects of the army whose turn begins are armed. Start at most one on each slow poll, using
   unscaled time between completions. */
void pollPulses(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (battle->effectBusy || (game.now - battle->lastEffect < effectDelayMs))
    {
        return;
    }

    for (int i = 0; i < battle->pulseCount; i++)
    {
        Pulse & pulse = battle->pulses.at(i);

        if (pulse.phase != PulsePhase::Armed)
        {
            continue;
        }

        game.events(battle_event::CellActed{.cell = pulse.center});
        battle->effectBusy = true;
        pulse.phase = PulsePhase::Touchdown;
        /* Arming does not pause the sprite. Reissuing the Pulsa pose at the same anchor
           clears the delay but retains the next SET step. Vortex changes altitude. */
        const int next = pulse.frame + 1;
        const bool resume =
            !pulse.vortex && (pulse.action == 0) && (pulse.delay != 0) && (next < battle->timing.pulse.front().count);
        pulse.frame = resume ? next : 0;
        pulse.delay = 0;
        pulse.action = static_cast<int>(pulse.vortex);
        return;
    }

    battle->phase.finishPulses();

    if (battle->phase.is(Phase::Withdrawing))
    {
        battle->noSelection = true;
    }
    else if (!battle->noSelection)
    {
        const Position pos = battlefield.units.at(battlefield.selected).position;
        game.events(battle_event::CellActed{.cell = pos});
    }
}
