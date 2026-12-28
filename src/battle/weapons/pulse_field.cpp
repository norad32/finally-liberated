#include "battle/weapons/pulse_field.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/weapons/vortex_missile.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/timing.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace
{

constexpr int effectDelayMs = 750;

bool tickPulse(BattleGame & game, Pulse & pulse, int elapsed)
{
    const BattleTiming & timing = game.battlefield.battle->timing;

    if (pulse.stage == MovingBarrageStage::Detonate)
    {
        weapon::detonatePulsa(game, pulse);
    }

    if (pulse.stage == MovingBarrageStage::Drifting)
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
        if ((pulse.stage == MovingBarrageStage::Dormant) || (pulse.stage == MovingBarrageStage::Armed))
        {
            pulse.delay += times.ms.front();
            continue;
        }

        pulse.delay = 0;

        if (pulse.stage == MovingBarrageStage::Expiring)
        {
            return false;
        }

        if (pulse.vortex && (pulse.stage == MovingBarrageStage::Touchdown))
        {
            weapon::resolveVortex(game, pulse);
        }
        else if (pulse.stage == MovingBarrageStage::Touchdown)
        {
            pulse.stage = MovingBarrageStage::Detonate;
        }
        else if (pulse.stage == MovingBarrageStage::Expanding)
        {
            if (!weapon::finishExpandingPulsa(game, pulse))
            {
                return false;
            }
        }
        else
        {
            pulse.stage = MovingBarrageStage::Dormant;
            pulse.delay = times.ms.front();
        }

        break;
    }

    return true;
}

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

        if (!push.drop)
        {
            push.drop.emplace();
            return;
        }

        if (advanceDrop(unit, push.flight, *push.drop, elapsed))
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
            const auto pulses = std::span{battle->pulses}.subspan(static_cast<size_t>(i));
            std::ranges::move(pulses.subspan(1, static_cast<size_t>(battle->pulseCount - i)), pulses.begin());
        }
        else if (pulse.stage < MovingBarrageStage::Dormant)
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

/* Only the effects of the army whose phase begins are armed. Start at most one on each slow poll, using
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

        if (pulse.stage != MovingBarrageStage::Armed)
        {
            continue;
        }

        game.events(battle_event::LocationActed{.cell = pulse.centre});
        battle->effectBusy = true;
        pulse.stage = MovingBarrageStage::Touchdown;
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

    battle->activity.finishPulses();

    if (battle->activity.is(BattleActivity::MovingRoutedUnits))
    {
        battle->noSelection = true;
    }
    else if (!battle->noSelection)
    {
        const Position pos = battlefield.units.at(battlefield.selected).position;
        game.events(battle_event::LocationActed{.cell = pos});
    }
}
