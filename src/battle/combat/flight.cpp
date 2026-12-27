#include "battle/combat/flight.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include <cstdlib>
#include <utility>

namespace
{

int missileSheet(const BattleTiming & timing, int key)
{
    for (int i = 0; (i < missile_art::missileSheets) && (timing.missiles.at(i).key != 0); i++)
    {
        if (timing.missiles.at(i).key == key)
        {
            return i;
        }
    }

    return -1;
}

} // namespace

/* Advance the major coordinate in fixed steps. The intercept and projected coordinate each
   truncate separately. */
FlightPoint projectilePosition(const Projectile & projectile, int frame)
{
    const FlightPoint start{.point = {.x = projectile.x, .y = projectile.y}, .height = projectile.height};

    if (frame == 0)
    {
        return start;
    }

    const bool horizontal = abs(projectile.dx) >= abs(projectile.dy);
    const int major = horizontal ? projectile.dx : projectile.dy;
    const int minor = horizontal ? projectile.dy : projectile.dx;

    if (major == 0)
    {
        return start;
    }

    const int first = horizontal ? projectile.x : projectile.y;
    const int end = first + major;
    constexpr int dropStep = 15;
    const int travel = projectile.pulsa ? Projectile::pulseStep : Projectile::flightStep;
    const int defaultStep = projectile.dropping ? dropStep : travel;
    const int step = projectile.travelStep != 0 ? projectile.travelStep : defaultStep;
    const int axis = first + ((major < 0 ? -step : step) * frame);
    const int other = (horizontal ? projectile.y : projectile.x) + minor + (minor * axis / major) - (minor * end / major);
    int endZ = projectile.pulsa ? board::elevationStep : board::elevationStep / 2;

    if (projectile.missile != Missile::None)
    {
        endZ = projectile.endHeight;
    }
    else if (projectile.dropping)
    {
        endZ = projectile.pulsa ? 0 : 2 * projectile.height;
    }

    const int dz = endZ - projectile.height;
    return {
        .point = {.x = horizontal ? axis : other, .y = horizontal ? other : axis},
        .height = endZ + (dz * axis / major) - (dz * end / major),
    };
}

/* The victim follows a slower path. Each squad member shares the trajectory but has a
   separate SET clock. The leader triggers landing. Scatter the squad before removing its
   children and finally its leader. */
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed)
{
    const bool squad = unit->isSquad();

    for (int i = squad ? 0 : 4; i < board::squadMembers; i++)
    {
        if (squad && !unit->isAlive(i))
        {
            continue;
        }

        const UnitTiming & timing = memberTiming(unit->timing, i);
        const auto & steps = squad ? timing.walk.at(projectile->angle) : timing.drive.front().at(projectile->angle);
        projectile->drop_delay.at(i) -= elapsed;

        while ((projectile->drop_delay.at(i) <= 0) && (projectile->drop_steps.at(i) < projectile->steps))
        {
            int index = (projectile->drop_steps.at(i) != 0) ? projectile->drop_frame.at(i) + 1 : 0;

            if (index >= steps.count)
            {
                index = 0;
            }

            projectile->drop_frame.at(i) = index;
            projectile->drop_steps.at(i)++;
            projectile->drop_delay.at(i) += steps.steps.at(index).ms + unit->memberDelays.at(i);
        }
    }

    projectile->remaining = projectile->drop_delay.at(board::leader);
    return projectile->remaining > 0;
}

void flight::fly(Battle & battle, Projectile * projectile, int angle, int tx, int ty, int span)
{
    constexpr int missedBeam = 899;
    projectile->dx = tx - projectile->x;
    projectile->dy = ty - projectile->y;
    const int major = abs(projectile->dx) > abs(projectile->dy) ? abs(projectile->dx) : abs(projectile->dy);
    projectile->angle = angle;
    projectile->sheet = missileSheet(battle.timing, projectile->missed_beam ? missedBeam : projectile->weapon->primary);
    const int duration = projectile->sheet < 0 ? 0 : battle.timing.missiles.at(projectile->sheet).flight.at(angle).ms.front();
    projectile->steps = (major / Projectile::flightStep) + 1;
    projectile->remaining = projectile->delay;
    battle.phase.followShot(duration * ((span / Projectile::flightStep) + 1) / 2);
}

void flight::leaveTrail(Battle & battle, const Projectile & shot)
{
    if (std::cmp_less(battle.trail_count, battle.trails.size()))
    {
        battle.trails.at(battle.trail_count++) = shot;
    }
}

void flight::stepProjectile(const Battle & battle, const EventSink & events, Projectile * projectile, int elapsed)
{
    /* Only a nonzero delay consumes elapsed time. The leading Kustom hit starts at zero, so
       its first visit just enters frame 1. */
    if (projectile->remaining != 0)
    {
        projectile->remaining -= elapsed;
    }

    if ((projectile->sheet < 0) || (projectile->remaining > 0))
    {
        return;
    }

    const auto & times = battle.timing.missiles.at(projectile->sheet).flight.at(projectile->angle);
    const bool trailDisabled =
        (projectile->missile != Missile::None) || (projectile->weapon->effect() == WeaponEffect::LiftaDroppa);
    const int trail = trailDisabled ? -1 : missileSheet(battle.timing, projectile->weapon->secondary);

    /* A new sprite appears at the preceding position and advances on the following animation
       tick. */
    while ((projectile->remaining <= 0) && (projectile->frame < projectile->steps - 1))
    {
        const int j = projectile->frame++;
        projectile->remaining += times.ms.at(j % times.count);

        if (trail >= 0)
        {
            const FlightPoint at = projectilePosition(*projectile, j);
            events(battle_event::SmokeTrailed{
                .sheet = trail,
                .direction = projectile->angle,
                .x = at.point.x,
                .y = at.point.y,
                .height = at.height,
            });
        }
    }
}
