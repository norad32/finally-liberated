#include "fl/battle/projectiles.hpp"
#include "battle/flight.hpp"
#include "battle/impact.hpp"
#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/battle_view.hpp"
#include <cstddef>
#include <cstring>
#include <span>
#include <utility>

namespace
{

constexpr int flashOffset = 10;
constexpr int effectFrames = game_limits::effectFrames;
constexpr int lastSmokeFrame = effectFrames + game_limits::wreckFrames;
constexpr int impactDelayMs = 200;

/* Event 7 belongs to the first falling frame. Resolve all missile, splash and crater rolls
   for the tick before advancing the falling unit. */
void startBlasts(Session & session, CosmeticRandom random, Fallen * item)
{
    Battle * battle = session.battle.get();
    const Unit * unit = &session.units.at(item->blast_owner - 1);
    const UnitArt * art = unit->art;
    const Pose * pose = &art->idle.at(art->start.at(board::heading(unitFrame(unit))) + session.viewOf(*unit).pose_frame.at(4));
    item->blast_owner = 0;

    for (int i = 1; i < art->channels; i++)
    {
        const Sprite * part = &pose->layers.at(i);
        const int delay = 100 + (random.draw("death_event:1") % 200);

        if (std::cmp_equal(battle->secondary_count, battle->secondary.size()))
        {
            continue;
        }

        battle->secondary.at(battle->secondary_count++) = Blast{
            .x = item->x + part->dx,
            .y = item->y + part->dy - flashOffset,
            .frame = -1,
            .remaining = delay,
        };
    }
}

/* A vehicle hit leaves a one-shot explosion followed by twenty smoke cycles. Neither
   effect holds up the battle phase. */
void tickBurst(Battle & battle, const BattleView & view, VehicleBurst & burst, int elapsed)
{
    if (burst.cycles == 0)
    {
        return;
    }

    if (burst.delay == 0)
    {
        burst.delay = (burst.frame != 0) ? view.wreck_smoke.front().duration : view.explosion.front().duration;
    }
    else
    {
        burst.delay -= elapsed;
    }

    while (burst.delay <= 0)
    {
        burst.frame++;

        if (burst.frame == effectFrames)
        {
            /* The newly allocated smoke sprite starts next tick. */
            burst.delay = 0;
            break;
        }

        if (burst.frame == lastSmokeFrame)
        {
            if ((--burst.cycles) == 0)
            {
                battle.burning--;
                break;
            }

            burst.frame = effectFrames;
        }

        const Pose & pose =
            burst.frame < effectFrames ? view.explosion.at(burst.frame) : view.wreck_smoke.at(burst.frame - effectFrames);
        burst.delay += pose.duration;
    }
}

void tickWrecks(Battle & battle, const BattleView & view, int elapsed)
{
    for (auto & loss : std::span{battle.fallen}.first(battle.fallen_count))
    {
        tickBurst(battle, view, loss.burst, elapsed);
    }

    for (auto & burst : battle.vortexBursts)
    {
        tickBurst(battle, view, burst.animation, elapsed);
    }

    std::erase_if(battle.vortexBursts, [](const VortexBurst & burst) { return burst.animation.cycles == 0; });
}

void advanceClouds(int elapsed, Battle * battle, const BattleView & view)
{
    int visible = 0;

    for (int i = 0; i < battle->cloud_count; i++)
    {
        Cloud cloud = battle->clouds.at(i);
        const auto & steps = view.collapse.at(cloud.action);

        if (cloud.delay == 0)
        {
            cloud.delay = steps.at(0).duration;
        }
        else
        {
            cloud.delay -= elapsed;
        }

        constexpr int collapseFrames = 7;

        while (cloud.delay <= 0)
        {
            cloud.frame++;

            if ((cloud.frame >= collapseFrames) || (steps.at(cloud.frame).count == 0))
            {
                break;
            }

            cloud.delay += steps.at(cloud.frame).duration;
        }

        if ((cloud.frame < collapseFrames) && (steps.at(cloud.frame).count != 0))
        {
            battle->clouds.at(visible++) = cloud;
        }
    }

    battle->cloud_count = visible;
}

void advanceLeaks(int elapsed, Session * session, Battle * battle)
{
    BattleView & view = *session->battleView;

    for (HullSmoke & puff : battle->leaks)
    {
        if ((session->units.at(puff.unitIndex).flags & unit_flag::destroyed) != 0U)
        {
            puff.cycles = 0;
            continue;
        }

        const auto steps = puff.bursting ? std::span<const Pose>{view.collapse.at(2)} : std::span<const Pose>{view.hull_smoke};

        if (puff.delay == 0)
        {
            puff.delay = steps.front().duration;
        }
        else
        {
            puff.delay -= elapsed;
        }

        while (puff.delay <= 0)
        {
            puff.frame++;

            if (std::cmp_greater_equal(puff.frame, steps.size()) || (steps.subspan(puff.frame).front().count == 0))
            {
                puff.frame = 0;

                if (puff.bursting)
                {
                    // The callback creates a new attached sprite for the next tick.
                    puff.bursting = false;
                    puff.delay = 0;
                    break;
                }

                if ((--puff.cycles) == 0)
                {
                    break;
                }
            }

            puff.delay += steps.subspan(puff.frame).front().duration;
        }
    }

    std::erase_if(battle->leaks, [](const HullSmoke & puff) { return puff.cycles == 0; });
}

void advanceSmoke(int elapsed, Battle * battle, const BattleView & view)
{
    int visible = 0;

    for (int i = 0; i < battle->smoke_count; i++)
    {
        Smoke puff = battle->smoke.at(i);
        const auto & steps = view.missiles.at(puff.sheet).at(puff.direction);
        const int length = view.missile_length.at(puff.sheet).at(puff.direction);

        if (puff.remaining == 0)
        {
            puff.remaining = steps.at(0).duration;
        }
        else
        {
            puff.remaining -= elapsed;
        }

        while ((puff.remaining <= 0) && (++puff.frame < length))
        {
            puff.remaining += steps.at(puff.frame).duration;
        }

        if (puff.frame < length)
        {
            battle->smoke.at(visible++) = puff;
        }
    }

    battle->smoke_count = visible;
}

void advanceTrails(int elapsed, const Session & session)
{
    Battle * battle = session.battle.get();
    int visible = 0;

    for (int i = 0; i < battle->trail_count; i++)
    {
        Projectile projectile = battle->trails.at(i);
        flight::stepProjectile(session, &projectile, elapsed);

        if (projectile.remaining > 0)
        {
            battle->trails.at(visible++) = projectile;
        }
    }

    battle->trail_count = visible;
}

void advanceSecondaryBlasts(int elapsed, Battle * battle, const BattleView & view)
{
    int visible = 0;

    for (int i = 0; i < battle->secondary_count; i++)
    {
        Blast burst = battle->secondary.at(i);
        burst.remaining -= elapsed;

        while ((burst.remaining <= 0) && (++burst.frame < effectFrames))
        {
            burst.remaining += view.explosion.at(burst.frame).duration;
        }

        if (burst.frame < effectFrames)
        {
            battle->secondary.at(visible++) = burst;
        }
    }

    battle->secondary_count = visible;
}

void advanceFlashes(int elapsed, Session & session)
{
    Battle * battle = session.battle.get();
    BattleView & view = *session.battleView;

    /* Each center flash owns its callback. An active casualty keeps its completion delay even
       if the flash ends first. */
    int active = 0;

    for (int i = 0; i < battle->blast_count; i++)
    {
        Blast blast = battle->blasts.at(i);

        /* A new sprite advances on the next tick. */
        if (blast.remaining == 0)
        {
            blast.remaining = view.flash.front().duration;
            exposeImpact(session, blast);
        }
        else
        {
            blast.remaining -= elapsed;
        }

        while ((blast.remaining <= 0) && (++blast.frame < effectFrames))
        {
            blast.remaining += view.flash.at(blast.frame).duration;
            exposeImpact(session, blast);
        }

        if (blast.frame < effectFrames)
        {
            battle->blasts.at(active++) = blast;
        }
        else if ((battle->pending != field_action::complete) && (battle->pending != field_action::barrage))
        {
            battle->pending = field_action::pause;
            battle->delay = impactDelayMs;
        }
    }

    battle->blast_count = active;
}

void updateLiftBeam(Session * session, Battle * battle, int first, Projectile & p, int elapsed)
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
        const auto & beam = session->battleView->lift_beam.at(
            static_cast<size_t>((session->units.at(p.target).unitType->flags & unit_type_flag::wide) != 0U));

        if (p.beam_delay < 0)
        {
            p.beam_delay = beam.at(0).duration;
        }
        else
        {
            p.beam_delay -= elapsed;
        }

        while (p.beam_delay <= 0)
        {
            p.beam_frame = binary::toggleLowBit(p.beam_frame);
            p.beam_delay += beam.at(p.beam_frame).duration;
        }
    }
}

void advanceShields(Battle * battle, const BattleView & view, int elapsed)
{
    std::erase_if(battle->shields,
                  [&view, elapsed](ShieldFlash & flash)
                  {
                      const auto & frames = view.shieldArt.at(flash.bank);

                      if (flash.delay == 0)
                      {
                          flash.delay = frames.front().duration;
                      }
                      else
                      {
                          flash.delay -= elapsed;
                      }

                      while (flash.delay <= 0)
                      {
                          flash.frame++;

                          if (std::cmp_greater_equal(flash.frame, frames.size()))
                          {
                              return true;
                          }

                          flash.delay += frames.at(flash.frame).duration;
                      }

                      return false;
                  });
}

bool advanceShot(Game & game, Projectile & shot, int first, int elapsed)
{
    auto & session = game.session;
    auto & battle = *session.battle;

    if (!shot.dropping)
    {
        flight::stepProjectile(session, &shot, elapsed);
    }

    if (shot.redirected && (shot.remaining <= 0))
    {
        combat::redirectShot(game, &shot);
    }

    updateLiftBeam(&session, &battle, first, shot, elapsed);

    if (shot.lift && (shot.dropping || (shot.remaining <= 0)) && !combat::dropVictim(game, &shot, elapsed))
    {
        return false;
    }

    if (shot.remaining > 0)
    {
        return true;
    }

    return combat::resolveProjectile(game, shot);
}

void advanceVolley(Game * game, int elapsed, Battle * battle)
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

void advanceProjectiles(Game * game, int elapsed)
{
    Session * session = &game->session;
    Battle * battle = session->battle.get();
    const BattleView & view = *session->battleView;
    advanceShields(battle, view, elapsed);

    if (battle->burning != 0)
    {
        tickWrecks(*battle, view, elapsed);
    }

    if ((battle->pulse_count != 0) || (battle->push_count != 0))
    {
        advancePulses(game, elapsed);
    }

    advanceClouds(elapsed, battle, view);
    advanceLeaks(elapsed, session, battle);
    advanceSmoke(elapsed, battle, view);
    advanceTrails(elapsed, *session);
    advanceSecondaryBlasts(elapsed, battle, view);
    advanceFlashes(elapsed, game->session);
    advanceVolley(game, elapsed, battle);

    /* Impacted units advance after projectiles. Vehicles hit by the same splash finish newest
       sprite first, reversing the hit order. */
    for (int i = battle->fallen_count - 1; i >= 0; i--)
    {
        Fallen * item = &battle->fallen.at(i);

        if (item->crashingUnit != 0)
        {
            if (combat_effects::advanceCrash(*game, *item, elapsed))
            {
                battle->loss_order.at(battle->recorded_count++) = i;
            }

            continue;
        }

        if (item->blast_owner != 0)
        {
            startBlasts(game->session, CosmeticRandom{game->rng}, item);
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
