#include "fl/battle/projectiles.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/impact.hpp"
#include "battle/weapons/landing.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/phase.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <cstddef>
#include <cstring>

namespace
{

constexpr int impactDelayMs = 200;

void advanceTrails(int elapsed, Battle & battle, const EventSink & events)
{
    int visible = 0;

    for (int i = 0; i < battle.trailCount; i++)
    {
        Projectile projectile = battle.trails.at(i);
        weapon::stepProjectile(battle, events, projectile, elapsed);

        if (projectile.flight.remaining > 0)
        {
            battle.trails.at(visible++) = projectile;
        }
        else if (projectile.weapon->effect() == WeaponEffect::WeirdboyTower)
        {
            /* As in the original, a missed tower shot that leaves the map also ends the wait
               for shots fired after it. */
            battle.impactForgotten = true;
        }
    }

    battle.trailCount = visible;
}

void advanceFlashes(int elapsed, Battle & battle, const EventSink & events)
{
    const auto & times = battle.timing.blast.ms;

    /* Each center flash owns its callback. An active casualty keeps its completion delay even
       if the flash ends first. */
    int active = 0;

    for (int i = 0; i < battle.blastCount; i++)
    {
        Blast blast = battle.blasts.at(i);

        /* A new sprite advances on the next tick. */
        if (blast.remaining == 0)
        {
            blast.remaining = times.front();
            events(battle_event::BlastSpread{.x = blast.x, .y = blast.y, .frame = blast.frame});
        }
        else
        {
            blast.remaining -= elapsed;
        }

        while ((blast.remaining <= 0) && (++blast.frame < missile_art::blastFrames))
        {
            blast.remaining += times.at(blast.frame);
            events(battle_event::BlastSpread{.x = blast.x, .y = blast.y, .frame = blast.frame});
        }

        if (blast.frame < missile_art::blastFrames)
        {
            battle.blasts.at(active++) = blast;
        }
        else if (!battle.phase.is(Phase::UnitDone) && !battle.phase.is(Phase::Barrage))
        {
            battle.phase.pause(impactDelayMs);
        }
    }

    battle.blastCount = active;
}

void updateLiftBeam(Battlefield & battlefield, Battle & battle, int first, Projectile & shot, int elapsed)
{
    /* The first beam attaches to the victim. The last holds the
       payload until landing, even after the middle beams expire. */
    if (shot.firstBeam && (shot.flight.remaining <= 0))
    {
        for (int j = first; j < battle.shotCount; j++)
        {
            if (!battle.shots.at(j).lift || (battle.shots.at(j).target != shot.target))
            {
                continue;
            }

            battle.shots.at(j).beamDelay = -1;
            break;
        }
    }

    if (shot.beamDelay != 0)
    {
        const auto & beam =
            battle.timing.liftBeam.at(static_cast<size_t>(battlefield.units.at(shot.target).unitType->isWide()));

        if (shot.beamDelay < 0)
        {
            shot.beamDelay = beam.ms.front();
        }
        else
        {
            shot.beamDelay -= elapsed;
        }

        while (shot.beamDelay <= 0)
        {
            shot.beamFrame = binary::toggleLowBit(shot.beamFrame);
            shot.beamDelay += beam.ms.at(shot.beamFrame);
        }
    }
}

bool advanceShot(BattleGame & game, Projectile & shot, int first, int elapsed)
{
    auto & battlefield = game.battlefield;
    auto & battle = *battlefield.battle;

    if (!shot.dropping)
    {
        const bool waiting = shot.flight.frame == 0;
        weapon::stepProjectile(battle, game.events, shot, elapsed);

        if (waiting && (shot.flight.frame != 0) && (shot.weapon->effect() == WeaponEffect::WeirdboyTower))
        {
            weapon::dischargeTower(game, shot);
        }
    }

    if (shot.redirected && (shot.flight.remaining <= 0))
    {
        combat::redirectShot(game, shot);
    }

    updateLiftBeam(battlefield, battle, first, shot, elapsed);

    if (shot.lift && (shot.dropping || (shot.flight.remaining <= 0)) && !weapon::dropVictim(game, shot, elapsed))
    {
        return false;
    }

    if (shot.flight.remaining > 0)
    {
        return true;
    }

    return combat::resolveProjectile(game, shot);
}

void advanceVolley(BattleGame & game, int elapsed, Battle & battle)
{
    /* New sprites go to the front, so the last mount resolves first on simultaneous impacts. A
       destroyed target is then absent from earlier shots' splash damage. Compact toward the
       end to preserve launch order between ticks. */
    int first = battle.shotCount;
    int previous = 0;

    for (int i = battle.shotCount - 1; i >= 0; i--)
    {
        Projectile shot = battle.shots.at(i);

        if (!advanceShot(game, shot, first, elapsed))
        {
            continue;
        }

        if (i < battle.volleyStart)
        {
            previous++;
        }

        battle.shots.at(--first) = shot;
    }

    battle.shotCount -= first;

    if ((first != 0) && (battle.shotCount != 0))
    {
        memmove(battle.shots.data(), &battle.shots.at(first), battle.shotCount * sizeof *battle.shots.data());
    }

    battle.volleyStart = previous;
}

} // namespace

void advanceProjectiles(BattleGame & game, int elapsed)
{
    Battle * battle = game.battlefield.battle.get();
    advanceTrails(elapsed, *battle, game.events);
    advanceFlashes(elapsed, *battle, game.events);
    weapon::advanceFires(game, elapsed);
    advanceVolley(game, elapsed, *battle);
    weapon::advanceSparks(game, elapsed);

    /* Impacted units advance after projectiles. Vehicles hit by the same splash finish newest
       sprite first, reversing the hit order. */
    for (int i = battle->fallenCount - 1; i >= 0; i--)
    {
        Fallen & item = battle->fallen.at(i);

        if (item.crashingUnit != 0)
        {
            if (combat::advanceCrash(game, i, elapsed))
            {
                battle->lossOrder.at(battle->recordedCount++) = i;
            }

            continue;
        }

        if (item.fallingMs <= 0)
        {
            continue;
        }

        item.fallingMs -= elapsed;

        if (item.fallingMs <= 0)
        {
            battle->lossOrder.at(battle->recordedCount++) = i;
        }
    }
}
