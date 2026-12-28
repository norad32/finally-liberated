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
#include "fl/battle/timing.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <span>
#include <variant>

namespace
{

constexpr int impactDelayMs = 200;

// A Weirdboy Tower recoils whenever a shot leaves it, whether it hits or not.
void stepShot(BattleGame & game, Projectile & shot, int elapsed)
{
    const bool waiting = shot.flight.frame == 0;
    weapon::stepProjectile(*game.battlefield.battle, game.events, shot, elapsed);

    if (waiting && (shot.flight.frame != 0) && (shot.weapon->effect() == WeaponEffect::WeirdboyTower))
    {
        weapon::dischargeTower(game, shot);
    }
}

void advanceTrails(BattleGame & game, int elapsed)
{
    Battle & battle = *game.battlefield.battle;
    int visible = 0;

    for (int i = 0; i < battle.trailCount; i++)
    {
        Projectile projectile = battle.trails.at(i);
        stepShot(game, projectile, elapsed);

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

// The first beam attaches to the victim. The last one holds it until it lands.
void startGlow(Battle & battle, int first, int target)
{
    for (int i = first; i < battle.shotCount; i++)
    {
        Projectile & shot = battle.shots.at(i);

        if (shot.isLifting() && (shot.target == target))
        {
            std::get<LiftBeam>(shot.data).glowDelay = -1;
            break;
        }
    }
}

void advanceGlow(LiftBeam & beam, const FrameTimes<2> & times, int elapsed)
{
    if (beam.glowDelay == 0)
    {
        return;
    }

    if (beam.glowDelay < 0)
    {
        beam.glowDelay = times.ms.front();
    }
    else
    {
        beam.glowDelay -= elapsed;
    }

    while (beam.glowDelay <= 0)
    {
        beam.glowFrame = binary::toggleLowBit(beam.glowFrame);
        beam.glowDelay += times.ms.at(beam.glowFrame);
    }
}

// Returns false once the victim has landed.
bool advanceLiftBeam(BattleGame & game, Projectile & shot, int first, int elapsed)
{
    auto * beam = std::get_if<LiftBeam>(&shot.data);

    if (beam == nullptr)
    {
        return true;
    }

    const Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;

    if (beam->first && (shot.flight.remaining <= 0))
    {
        startGlow(battle, first, shot.target);
    }

    const bool wide = battlefield.units.at(shot.target).unitType->isWide();
    advanceGlow(*beam, battle.timing.liftBeam.at(static_cast<size_t>(wide)), elapsed);

    const bool falling = beam->last && (beam->drop || (shot.flight.remaining <= 0));
    return !falling || weapon::dropVictim(game, shot, elapsed);
}

bool advanceShot(BattleGame & game, Projectile & shot, int first, int elapsed)
{
    if (!shot.isFalling())
    {
        stepShot(game, shot, elapsed);
    }

    if (shot.redirected && (shot.flight.remaining <= 0))
    {
        combat::redirectShot(game, shot);
    }

    if (!advanceLiftBeam(game, shot, first, elapsed))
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
        const std::span shots{battle.shots};
        std::ranges::move(shots.subspan(static_cast<size_t>(first), static_cast<size_t>(battle.shotCount)), shots.begin());
    }

    battle.volleyStart = previous;
}

// The others have missed and are only seen flying on.
bool hasEffect(const Projectile & shot)
{
    if ((shot.result != combat::ImpactResult::None) || (shot.area != 0))
    {
        return true;
    }

    switch (shot.weapon->effect())
    {
        case WeaponEffect::BarrageMissile:
        case WeaponEffect::WarpMissile:
        case WeaponEffect::VortexMissile:
        case WeaponEffect::PulsaRokkit:
        case WeaponEffect::Flame:
            return true; // Decided on the way or on landing.

        case WeaponEffect::LiftaDroppa:
            return shot.isLifting();

        case WeaponEffect::WeirdboyTower:
            return std::holds_alternative<TowerOverload>(shot.data);

        case WeaponEffect::AreaShot:
        case WeaponEffect::BubbleChukka:
        case WeaponEffect::DestroyerRockets:
        case WeaponEffect::KustomKannon:
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            break;
    }

    return false;
}

} // namespace

/* A miss can still be visible beyond the target when contact ends.
   Keep its sprite independent of the next gunner's attack. */
void releaseMisses(Battle & battle)
{
    int active = 0;

    for (int i = 0; i < battle.shotCount; i++)
    {
        const Projectile projectile = battle.shots.at(i);

        if (hasEffect(projectile))
        {
            battle.shots.at(active++) = projectile;
        }
        else
        {
            weapon::leaveTrail(battle, projectile);
        }
    }

    battle.shotCount = active;
}

void advanceProjectiles(BattleGame & game, int elapsed)
{
    Battle * battle = game.battlefield.battle.get();
    advanceTrails(game, elapsed);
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
