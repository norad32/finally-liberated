#include "fl/battle/projectiles.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/impact.hpp"
#include "battle/weapons/effects.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/phase.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <cstddef>
#include <cstring>

namespace
{

constexpr int impactDelayMs = 200;

void advanceTrails(int elapsed, Battle * battle, const EventSink & events)
{
    int visible = 0;

    for (int i = 0; i < battle->trail_count; i++)
    {
        Projectile projectile = battle->trails.at(i);
        flight::stepProjectile(*battle, events, &projectile, elapsed);

        if (projectile.remaining > 0)
        {
            battle->trails.at(visible++) = projectile;
        }
    }

    battle->trail_count = visible;
}

void advanceFlashes(int elapsed, Battle & battle, const EventSink & events)
{
    const auto & times = battle.timing.blast.ms;

    /* Each center flash owns its callback. An active casualty keeps its completion delay even
       if the flash ends first. */
    int active = 0;

    for (int i = 0; i < battle.blast_count; i++)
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

    battle.blast_count = active;
}

void updateLiftBeam(MatchState * session, Battle * battle, int first, Projectile & p, int elapsed)
{
    /* The first beam attaches to the victim. The last holds the
       payload until landing, even after the middle beams expire. */
    if (p.first_beam && (p.remaining <= 0))
    {
        for (int j = first; j < battle->shot_count; j++)
        {
            if (!battle->shots.at(j).lift || (battle->shots.at(j).target != p.target))
            {
                continue;
            }

            battle->shots.at(j).beam_delay = -1;
            break;
        }
    }

    if (p.beam_delay != 0)
    {
        const auto & beam = battle->timing.liftBeam.at(
            static_cast<size_t>((session->units.at(p.target).unitType->flags & unit_type_flag::wide) != 0U));

        if (p.beam_delay < 0)
        {
            p.beam_delay = beam.ms.front();
        }
        else
        {
            p.beam_delay -= elapsed;
        }

        while (p.beam_delay <= 0)
        {
            p.beam_frame = binary::toggleLowBit(p.beam_frame);
            p.beam_delay += beam.ms.at(p.beam_frame);
        }
    }
}

bool advanceShot(BattleGame & game, Projectile & shot, int first, int elapsed)
{
    auto & session = game.session;
    auto & battle = *session.battle;

    if (!shot.dropping)
    {
        flight::stepProjectile(battle, game.events, &shot, elapsed);
    }

    if (shot.redirected && (shot.remaining <= 0))
    {
        combat::redirectShot(game, &shot);
    }

    updateLiftBeam(&session, &battle, first, shot, elapsed);

    if (shot.lift && (shot.dropping || (shot.remaining <= 0)) && !weapon_effects::dropVictim(game, &shot, elapsed))
    {
        return false;
    }

    if (shot.remaining > 0)
    {
        return true;
    }

    return combat::resolveProjectile(game, shot);
}

void advanceVolley(BattleGame * game, int elapsed, Battle * battle)
{
    /* New sprites go to the front, so the last mount resolves first on simultaneous impacts. A
       destroyed target is then absent from earlier shots' splash damage. Compact toward the
       end to preserve launch order between ticks. */
    int first = battle->shot_count;
    int previous = 0;

    for (int i = battle->shot_count - 1; i >= 0; i--)
    {
        Projectile shot = battle->shots.at(i);

        if (!advanceShot(*game, shot, first, elapsed))
        {
            continue;
        }

        if (i < battle->volley_start)
        {
            previous++;
        }

        battle->shots.at(--first) = shot;
    }

    battle->shot_count -= first;

    if ((first != 0) && (battle->shot_count != 0))
    {
        memmove(battle->shots.data(), &battle->shots.at(first), battle->shot_count * sizeof *battle->shots.data());
    }

    battle->volley_start = previous;
}

} // namespace

void advanceProjectiles(BattleGame * game, int elapsed)
{
    Battle * battle = game->session.battle.get();
    advanceTrails(elapsed, battle, game->events);
    advanceFlashes(elapsed, *battle, game->events);
    advanceVolley(game, elapsed, battle);

    /* Impacted units advance after projectiles. Vehicles hit by the same splash finish newest
       sprite first, reversing the hit order. */
    for (int i = battle->fallen_count - 1; i >= 0; i--)
    {
        Fallen * item = &battle->fallen.at(i);

        if (item->crashingUnit != 0)
        {
            if (combat_effects::advanceCrash(*game, i, elapsed))
            {
                battle->loss_order.at(battle->recorded_count++) = i;
            }

            continue;
        }

        if (item->falling_ms <= 0)
        {
            continue;
        }

        item->falling_ms -= elapsed;

        if (item->falling_ms <= 0)
        {
            battle->loss_order.at(battle->recorded_count++) = i;
        }
    }
}
