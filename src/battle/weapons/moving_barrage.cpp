#include "battle/weapons/moving_barrage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/weapons/vortex_missile.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/timing.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace
{

constexpr int effectDelayMs = 750;

bool tickMovingBarrage(BattleGame & game, MovingBarrage & movingBarrage, int elapsed)
{
    const BattleTiming & timing = game.battlefield.battle->timing;

    if (movingBarrage.stage == MovingBarrageStage::Detonate)
    {
        weapon::detonatePulsa(game, movingBarrage);
    }

    if (movingBarrage.stage == MovingBarrageStage::Drifting)
    {
        weapon::tickVortexDrift(game, movingBarrage, elapsed);
        return true;
    }

    const auto & times =
        movingBarrage.vortex ? timing.vortex.at(movingBarrage.action) : timing.movingBarrage.at(movingBarrage.action);

    if (movingBarrage.delay == 0)
    {
        movingBarrage.delay = times.ms.at(movingBarrage.frame);
    }
    else
    {
        movingBarrage.delay -= elapsed;
    }

    while (movingBarrage.delay <= 0)
    {
        movingBarrage.frame++;

        if (movingBarrage.frame < times.count)
        {
            movingBarrage.delay += times.ms.at(movingBarrage.frame);
            continue;
        }

        movingBarrage.frame = 0;

        /* Only the initial transition to continuous playback resets the step clock. */
        if ((movingBarrage.stage == MovingBarrageStage::Dormant) || (movingBarrage.stage == MovingBarrageStage::Armed))
        {
            movingBarrage.delay += times.ms.front();
            continue;
        }

        movingBarrage.delay = 0;

        if (movingBarrage.stage == MovingBarrageStage::Expiring)
        {
            return false;
        }

        if (movingBarrage.vortex && (movingBarrage.stage == MovingBarrageStage::Touchdown))
        {
            weapon::resolveVortex(game, movingBarrage);
        }
        else if (movingBarrage.stage == MovingBarrageStage::Touchdown)
        {
            movingBarrage.stage = MovingBarrageStage::Detonate;
        }
        else if (movingBarrage.stage == MovingBarrageStage::Expanding)
        {
            if (!weapon::finishExpandingPulsa(game, movingBarrage))
            {
                return false;
            }
        }
        else
        {
            movingBarrage.stage = MovingBarrageStage::Dormant;
            movingBarrage.delay = times.ms.front();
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

void advanceMovingBarrages(BattleGame & game, int elapsed)
{
    Battle * battle = game.battlefield.battle.get();
    bool active = false;

    for (int i = battle->movingBarrageCount - 1; i >= 0; i--)
    {
        MovingBarrage & movingBarrage = battle->movingBarrages.at(i);

        if (!tickMovingBarrage(game, movingBarrage, elapsed))
        {
            battle->movingBarrageCount--;
            const auto movingBarrages = std::span{battle->movingBarrages}.subspan(static_cast<size_t>(i));
            std::ranges::move(movingBarrages.subspan(1, static_cast<size_t>(battle->movingBarrageCount - i)),
                              movingBarrages.begin());
        }
        else if (movingBarrage.stage < MovingBarrageStage::Dormant)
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
void pollMovingBarrages(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();

    if (battle->effectBusy || (game.now - battle->lastEffect < effectDelayMs))
    {
        return;
    }

    for (int i = 0; i < battle->movingBarrageCount; i++)
    {
        MovingBarrage & movingBarrage = battle->movingBarrages.at(i);

        if (movingBarrage.stage != MovingBarrageStage::Armed)
        {
            continue;
        }

        game.events(battle_event::LocationActed{.location = movingBarrage.centre});
        battle->effectBusy = true;
        movingBarrage.stage = MovingBarrageStage::Touchdown;
        /* Arming does not pause the sprite. Reissuing the Pulsa pose at the same anchor
           clears the delay but retains the next SET step. Vortex changes altitude. */
        const int next = movingBarrage.frame + 1;
        const bool resume = !movingBarrage.vortex && (movingBarrage.action == 0) && (movingBarrage.delay != 0) &&
                            (next < battle->timing.movingBarrage.front().count);
        movingBarrage.frame = resume ? next : 0;
        movingBarrage.delay = 0;
        movingBarrage.action = static_cast<int>(movingBarrage.vortex);
        return;
    }

    battle->activity.finishMovingBarrages();

    if (battle->activity.is(BattleActivity::MovingRoutedUnits))
    {
        battle->noSelection = true;
    }
    else if (!battle->noSelection)
    {
        const Position position = battlefield.units.at(battlefield.selected).position;
        game.events(battle_event::LocationActed{.location = position});
    }
}
