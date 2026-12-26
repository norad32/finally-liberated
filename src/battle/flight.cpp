#include "battle/flight.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/render/sprites.hpp"
#include "fl/session.hpp"
#include "fl/ui/battle_view.hpp"
#include <cstdlib>
#include <utility>

namespace
{

int missileSheet(const BattleView & view, int key)
{
    for (int i = 0; (i < missile_art::missileSheets) && (view.missile_key.at(i) != 0); i++)
    {
        if (view.missile_key.at(i) == key)
        {
            return i;
        }
    }

    return -1;
}

} // namespace

/* Advance the major coordinate in fixed steps. The intercept and projected coordinate each
   truncate separately. */
void projectilePosition(const Projectile * projectile, int frame, int * x, int * y, int * z)
{
    *x = projectile->x;
    *y = projectile->y;
    *z = projectile->height;

    if (frame == 0)
    {
        return;
    }

    const bool horizontal = abs(projectile->dx) >= abs(projectile->dy);
    const int major = horizontal ? projectile->dx : projectile->dy;
    const int minor = horizontal ? projectile->dy : projectile->dx;

    if (major == 0)
    {
        return;
    }

    const int start = horizontal ? projectile->x : projectile->y;
    const int end = start + major;
    constexpr int dropStep = 15;
    const int travel = projectile->pulsa ? Projectile::pulseStep : Projectile::flightStep;
    const int defaultStep = projectile->dropping ? dropStep : travel;
    const int step = projectile->travelStep != 0 ? projectile->travelStep : defaultStep;
    const int axis = start + ((major < 0 ? -step : step) * frame);
    const int other = (horizontal ? projectile->y : projectile->x) + minor + (minor * axis / major) - (minor * end / major);
    *x = horizontal ? axis : other;
    *y = horizontal ? other : axis;
    int endZ = projectile->pulsa ? board::elevationStep : board::elevationStep / 2;

    if (projectile->missile != Missile::None)
    {
        endZ = projectile->endHeight;
    }
    else if (projectile->dropping)
    {
        endZ = projectile->pulsa ? 0 : 2 * projectile->height;
    }

    const int dz = endZ - projectile->height;
    *z = endZ + (dz * axis / major) - (dz * end / major);
}

/* The victim follows a slower path. Each squad member shares the trajectory but has a
   separate SET clock. The leader triggers landing. Scatter the squad before removing its
   children and finally its leader. */
bool advanceDrop(const Unit * unit, Projectile * projectile, int elapsed)
{
    const bool squad = (unit->flags & unit_flag::squad) != 0U;

    for (int i = squad ? 0 : 4; i < board::squadMembers; i++)
    {
        if (squad && (unit->rolls.at(i) == 0U))
        {
            continue;
        }

        const UnitArt * art = memberArt(unit->art, i);
        const auto & poses = squad ? art->walk.at(projectile->angle) : art->drive.front().at(projectile->angle);
        projectile->drop_delay.at(i) -= elapsed;

        while ((projectile->drop_delay.at(i) <= 0) && (projectile->drop_steps.at(i) < projectile->steps))
        {
            int index = (projectile->drop_steps.at(i) != 0) ? projectile->drop_frame.at(i) + 1 : 0;

            if (std::cmp_equal(index, poses.size()) || (poses.at(index).count == 0))
            {
                index = 0;
            }

            projectile->drop_frame.at(i) = index;
            projectile->drop_steps.at(i)++;
            projectile->drop_delay.at(i) += poses.at(index).duration + unit->rolls.at(i);
        }
    }

    projectile->remaining = projectile->drop_delay.at(4);
    return projectile->remaining > 0;
}

void flight::fly(const Session & session, Projectile * projectile, int angle, int tx, int ty, int span)
{
    Battle * battle = session.battle.get();
    const BattleView & view = *session.battleView;
    constexpr int missedBeam = 899;
    projectile->dx = tx - projectile->x;
    projectile->dy = ty - projectile->y;
    const int major = abs(projectile->dx) > abs(projectile->dy) ? abs(projectile->dx) : abs(projectile->dy);
    projectile->angle = angle;
    projectile->sheet = missileSheet(view, projectile->missed_beam ? missedBeam : projectile->weapon->primary);
    const int duration = projectile->sheet < 0 ? 0 : view.missiles.at(projectile->sheet).at(angle).front().duration;
    projectile->steps = (major / Projectile::flightStep) + 1;
    projectile->remaining = projectile->delay;
    battle->pending = field_action::followContact;
    battle->delay = duration * ((span / Projectile::flightStep) + 1) / 2;
}

void flight::stepProjectile(const Session & session, Projectile * projectile, int elapsed)
{
    Battle * battle = session.battle.get();
    const BattleView & view = *session.battleView;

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

    const int length = view.missile_length.at(projectile->sheet).at(projectile->angle);
    const bool trailDisabled = (projectile->missile != Missile::None) ||
                               ((projectile->weapon->flags & weapon_flag::effectMask) == weapon_flag::liftBeam);
    const int trail = trailDisabled ? -1 : missileSheet(view, projectile->weapon->secondary);

    /* A new sprite appears at the preceding position and advances on the following animation
       tick. */
    while ((projectile->remaining <= 0) && (projectile->frame < projectile->steps - 1))
    {
        const int j = projectile->frame++;
        projectile->remaining += view.missiles.at(projectile->sheet).at(projectile->angle).at(j % length).duration;

        if ((trail < 0) || std::cmp_equal(battle->smoke_count, battle->smoke.size()))
        {
            continue;
        }

        Smoke * puff = &battle->smoke.at(battle->smoke_count++);
        *puff = Smoke{.direction = projectile->angle, .sheet = trail};
        projectilePosition(projectile, j, &puff->x, &puff->y, &puff->height);
    }
}
