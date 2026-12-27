#include "battle/combat/flight.hpp"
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
FlightPoint projectilePosition(const Flight & flight, int frame)
{
    const FlightPoint start{.point = {.x = flight.x, .y = flight.y}, .height = flight.height};

    if (frame == 0)
    {
        return start;
    }

    const bool horizontal = abs(flight.dx) >= abs(flight.dy);
    const int major = horizontal ? flight.dx : flight.dy;
    const int minor = horizontal ? flight.dy : flight.dx;

    if (major == 0)
    {
        return start;
    }

    const int first = horizontal ? flight.x : flight.y;
    const int end = first + major;
    const int step = major < 0 ? -flight.travelStep : flight.travelStep;
    const int axis = first + (step * frame);
    const int other = (horizontal ? flight.y : flight.x) + minor + (minor * axis / major) - (minor * end / major);
    const int dz = flight.endHeight - flight.height;
    return {
        .point = {.x = horizontal ? axis : other, .y = horizontal ? other : axis},
        .height = flight.endHeight + (dz * axis / major) - (dz * end / major),
    };
}

/* The victim follows a slower path. Each squad member shares the trajectory but has a
   separate SET clock. The leader triggers landing. Scatter the squad before removing its
   children and finally its leader. */
bool advanceDrop(const Unit & unit, Projectile & projectile, int elapsed)
{
    const bool squad = unit.isSquad();

    for (int i = squad ? 0 : 4; i < board::squadMembers; i++)
    {
        if (squad && !unit.isAlive(i))
        {
            continue;
        }

        const UnitTiming & timing = memberTiming(unit.timing, i);
        const auto & steps = squad ? timing.walk.at(projectile.flight.angle) : timing.drive.front().at(projectile.flight.angle);
        projectile.dropDelay.at(i) -= elapsed;

        while ((projectile.dropDelay.at(i) <= 0) && (projectile.dropSteps.at(i) < projectile.flight.steps))
        {
            int index = (projectile.dropSteps.at(i) != 0) ? projectile.dropFrame.at(i) + 1 : 0;

            if (index >= steps.count)
            {
                index = 0;
            }

            projectile.dropFrame.at(i) = index;
            projectile.dropSteps.at(i)++;
            projectile.dropDelay.at(i) += steps.steps.at(index).ms + unit.memberDelays.at(i);
        }
    }

    projectile.flight.remaining = projectile.dropDelay.at(board::leader);
    return projectile.flight.remaining > 0;
}

void weapon::fly(Battle & battle, Projectile & projectile, int angle, int tx, int ty, int span)
{
    constexpr int missedBeam = 899;
    Flight & flight = projectile.flight;
    flight.dx = tx - flight.x;
    flight.dy = ty - flight.y;
    const int major = abs(flight.dx) > abs(flight.dy) ? abs(flight.dx) : abs(flight.dy);
    flight.angle = angle;
    flight.sheet = missileSheet(battle.timing, projectile.missedBeam ? missedBeam : projectile.weapon->primary);
    const int duration = flight.sheet < 0 ? 0 : battle.timing.missiles.at(flight.sheet).flight.at(angle).ms.front();
    flight.steps = (major / Flight::shotStep) + 1;
    flight.remaining = flight.delay;
    battle.phase.followShot(duration * ((span / Flight::shotStep) + 1) / 2);
}

void weapon::leaveTrail(Battle & battle, const Projectile & shot)
{
    if (std::cmp_less(battle.trailCount, battle.trails.size()))
    {
        battle.trails.at(battle.trailCount++) = shot;
    }
}

void weapon::stepProjectile(const Battle & battle, const EventSink & events, Projectile & projectile, int elapsed)
{
    /* Only a nonzero delay consumes elapsed time. The leading Kustom hit starts at zero, so
       its first visit just enters frame 1. */
    if (projectile.flight.remaining != 0)
    {
        projectile.flight.remaining -= elapsed;
    }

    if ((projectile.flight.sheet < 0) || (projectile.flight.remaining > 0))
    {
        return;
    }

    const auto & times = battle.timing.missiles.at(projectile.flight.sheet).flight.at(projectile.flight.angle);
    const bool trailDisabled = projectile.weapon->isMissile() || (projectile.weapon->effect() == WeaponEffect::LiftaDroppa);
    const int trail = trailDisabled ? -1 : missileSheet(battle.timing, projectile.weapon->secondary);

    /* A new sprite appears at the preceding position and advances on the following animation
       tick. */
    while ((projectile.flight.remaining <= 0) && (projectile.flight.frame < projectile.flight.steps - 1))
    {
        const int j = projectile.flight.frame++;
        projectile.flight.remaining += times.ms.at(j % times.count);

        if (trail >= 0)
        {
            const FlightPoint at = projectilePosition(projectile.flight, j);
            events(battle_event::SmokeTrailed{
                .sheet = trail,
                .direction = projectile.flight.angle,
                .x = at.point.x,
                .y = at.point.y,
                .height = at.height,
            });
        }
    }
}
