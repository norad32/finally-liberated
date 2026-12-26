#include "battle/combat_rules.hpp"
#include "battle/damage.hpp"
#include "battle/flight.hpp"
#include "battle/force_field.hpp"
#include "battle/geometry.hpp"
#include "battle/roll.hpp"
#include "battle/special_attacks.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include <algorithm>
#include <cstdlib>

namespace combat_rules
{

constexpr int vortexDelayMs = 80;
constexpr int shotSpacingMs = 100;
constexpr unsigned minimumRange = 0x20U;

} // namespace combat_rules

namespace
{

/* Consume the direction even for a zero-length scatter. */
void scatterAim(Game & game, Position & cell)
{
    if ((combat::roll(game, "scatter_aim:1") % 3) == 0)
    {
        return;
    }

    const int first = combat::roll(game, "scatter_aim:2");
    int steps = binary::masked(first + 1, static_cast<unsigned>(combat::roll(game, "scatter_aim:3") + 3) & 3U);
    const int direction = binary::masked(combat::roll(game, "scatter_aim:4"), board::directionMask);

    while ((steps--) != 0)
    {
        cell = combat::adjacent(cell, direction);
    }

    cell = combat::clampToMap(game.session.map, cell);
}

void flyPulsa(const Session & session, Projectile & shot)
{
    Battle & battle = *session.battle;
    const combat::Point from{.x = shot.x, .y = shot.y};
    combat::Point to{.x = shot.x + shot.dx, .y = shot.y + shot.dy};
    const int span = combat::longestSide(from, to);

    if (shot.clipped)
    {
        to = combat::extendRay(session.map, from, to);
    }

    flight::fly(&battle, &shot, shot.angle, to.x, to.y, span);
    shot.steps = (combat::longestSide(from, to) / Projectile::pulseStep) + 1;
    battle.pending = field_action::focusCell;
    battle.delay = battle.missiles.at(shot.sheet).at(shot.angle).front().duration * ((span / Projectile::pulseStep) + 1) / 2;
    battle.area_focus = shot.cell;
}

int shotCount(const Unit & unit, int slot)
{
    return ((unit.flags & unit_flag::titan) != 0U) ? unit.quantity.at(slot) : unit.unitType->first.at(slot);
}

void accumulateHits(Projectile & shot, combat::ImpactResult result)
{
    if (shot.hits <= 0)
    {
        shot.hits = static_cast<int>(result);
    }
    else if (result == combat::ImpactResult::Penetrated)
    {
        shot.hits++;
    }
}

// Returns where the shot ends.
combat::Point resolveDirectShots(Game & game, const Unit & left, Unit & target, int slot, Projectile & shot)
{
    const Session & session = game.session;
    const Weapon * weapon = shot.weapon;
    /* The initial aim follows the leader sprite. Only a penetrating
       hit replaces that point with the center of the target tile. */
    combat::Point aim = combat::tilePoint(session.map, shot.cell);
    aim.y -= target.altitude;

    if ((target.flags & unit_flag::squad) != 0U)
    {
        int dx{};
        int dy{};
        memberOffset(&target, 4, &dx, &dy);
        aim.x += dx;
        aim.y += dy;
    }

    const int kind = unit_type_flag::kind(target.unitType->flags);
    const bool multi = (kind == 1) || (kind == 3) || (kind == 8);
    int shots = shotCount(left, slot);

    if (multi)
    {
        shots *= weapon->multiplier;

        if ((left.flags & unit_flag::squad) != 0U)
        {
            shots = std::min(shots, combat_rules::survivors(&left));
        }
    }

    const int chance = hitChance(&session, &left, &target, slot);

    while ((shots-- > 0) && (multi || (shot.hits <= 0)))
    {
        if (combat::roll(game, shot.hits > 0 ? "raw_attack_target:3" : "raw_attack_target:2") % board::percent <= chance)
        {
            accumulateHits(shot, combat::impact(game, &left, &target, weapon, aim));
        }
    }

    if (shot.hits == static_cast<int>(combat::ImpactResult::Deflected))
    {
        shot.redirected = true;
        shot.cell = Position{.x = aim.x, .y = aim.y, .facing = 0};
        return combat::tilePoint(session.map, shot.cell);
    }

    return shot.hits > 0 ? combat::tilePoint(session.map, target.position) : aim;
}

combat::Point aimBarrage(Game & game, const Unit & left, const Unit * target, int slot, Projectile & shot)
{
    const Session & session = game.session;
    shot.area = shotCount(left, slot) * shot.weapon->multiplier;

    if (!lineOfSight(&session.map,
                     left.position.x,
                     left.position.y,
                     left.altitude / board::elevationStep,
                     shot.cell.x,
                     shot.cell.y,
                     (target != nullptr) ? target->altitude / board::elevationStep : 0))
    {
        scatterAim(game, shot.cell);
    }

    shot.redirected = session.battle->fields && ((left.flags & unit_flag::titan) == 0U) &&
                      combat::coveredByField(&session.map, shot.cell) && ((combat::roll(game, "intercept_cell:1") % 3) != 0);
    return combat::tilePoint(session.map, shot.cell);
}

int shotHeading(combat::Point from, combat::Point to)
{
    const int dx = abs(to.x - from.x) / 2;
    const int dy = abs(to.y - from.y);

    if (dy > 2 * dx)
    {
        return to.y < from.y ? 0 : 4;
    }

    if (dx > 2 * dy)
    {
        return to.x < from.x ? board::west : 2;
    }

    if (to.y < from.y)
    {
        return to.x < from.x ? board::west + 1 : 1;
    }

    return to.x < from.x ? board::west - 1 : 3;
}

void projectVolley(const Session & session, const Unit & left, int slot, Projectile & shot, combat::Point aim)
{
    /* Fire from the displayed anchor. Unlike the impact marker, a plane above a flat tile set
       has no slope bias. */
    const bool aircraft = (left.flags & unit_flag::aircraft) != 0U;
    combat::Point anchor{
        .x = left.position.x * board::tilePixels,
        .y = (aircraft ? groundY(&session.map, left.position) : screenY(&session.map, left.position)) - left.altitude,
    };

    if ((left.flags & unit_flag::squad) != 0U)
    {
        int dx{};
        int dy{};
        memberOffset(&left, 4, &dx, &dy);
        anchor.x += dx;
        anchor.y += dy;
    }

    const auto & mount = left.unitType->offsets.at(slot);
    const combat::Point offset = combat::project(board::heading(left.position.facing), {.x = mount.at(0), .y = mount.at(1)});
    const combat::Point muzzle{.x = anchor.x + offset.x, .y = anchor.y + offset.y - mount.at(2)};
    const int angle = shotHeading(anchor, aim);
    const int span = combat::longestSide(muzzle, aim);
    shot.x = muzzle.x;
    shot.y = muzzle.y;
    shot.height = binary::signExtend(mount.at(2));

    if ((shot.hits == 0) && (shot.area == 0) && ((shot.weapon->flags & combat_rules::minimumRange) == 0U))
    {
        aim = combat::extendRay(session.map, muzzle, aim);
    }

    flight::fly(session.battle.get(), &shot, angle, aim.x, aim.y, span);

    if (shot.redirected)
    {
        shot.target = combat::fieldSource(&session, shot.cell);
    }
}

Missile missileKind(const Weapon & weapon)
{
    switch (weapon.flags & combat_rules::pulseMask)
    {
        case combat_rules::specialClass | 1U:
            return Missile::Barrage;

        case combat_rules::specialClass | 2U:
            return Missile::Warp;

        case combat_rules::specialClass | 4U:
            return Missile::Vortex;

        default:
            return Missile::None;
    }
}

void launchMissile(Game & game, const Unit & unit, Projectile & shot)
{
    auto & session = game.session;
    auto & battle = *session.battle;
    const bool vortex = shot.missile == Missile::Vortex;
    const auto from = unit.position;

    if (vortex)
    {
        combat_effects::scatterVortex(game, shot);
    }
    else
    {
        // Warp uses the Barrage hop count as the last critical hit's severity.
        shot.payload = 3 + (combat::roll(game, "launch_special:2") % 4);
    }

    const auto end = shot.cell;
    const int angle = tileDirection(from.x, from.y, end.x, end.y, 0);
    const auto & mount = unit.unitType->offsets.at((vortex || ((unit.flags & unit_flag::titan) != 0U)) ? 2 : 0);
    const combat::Point offset = combat::project(angle, {.x = mount.front(), .y = mount.at(1)});
    const combat::Point origin = combat::tilePoint(session.map, from);
    shot.height = binary::signExtend(mount.at(2));
    shot.endHeight = vortex ? board::elevationStep : shot.height + combat_rules::missileRise;
    shot.x = origin.x + offset.x;
    shot.y = origin.y + offset.y - shot.height;
    shot.delay = vortex ? combat_rules::vortexDelayMs : 1;
    const combat::Point muzzle{.x = shot.x, .y = shot.y};
    combat::Point aim = combat::tilePoint(session.map, end);
    aim.x += static_cast<int>(vortex && (from.x == end.x));
    const int span = combat::longestSide(muzzle, aim);

    if (shot.clipped)
    {
        aim = combat::extendRay(session.map, muzzle, aim);
    }

    const int pending = battle.pending;
    const int delay = battle.delay;
    flight::fly(&battle, &shot, angle, aim.x, aim.y, span);
    battle.area_focus = end;
    battle.pending = field_action::focusCell;

    if (vortex && (span <= combat_rules::shortSpan))
    {
        battle.pending = pending;
        battle.delay = delay;
    }
}

} // namespace

/* A ground salvo has no unit target. Each mount inherits the preceding
   mount's scattered cell, but the bank tests range against the original. */
void combat_effects::launch(Game * game, Unit * left, Unit * t, int slot, int previous, Position * cell)
{
    Session & session = game->session;
    Battle & battle = *session.battle;
    const Weapon * weapon = unitWeapon(left, slot);
    const unsigned effect = weapon->flags & combat_rules::effectMask;

    if (effect == combat_rules::burstEffect)
    {
        combat::liftAttack(*game, left, t, weapon, previous);
        return;
    }

    if ((effect == combat_rules::beamEffect) && (t != nullptr))
    {
        combat::kustomVolley(*game, left, t, weapon);
        return;
    }

    Projectile & shot = battle.shots.at(battle.shot_count++);
    shot = Projectile{
        .weapon = weapon,
        .source = session.unitIndex(left),
        .target = (t != nullptr) ? session.unitIndex(t) : -1,
        .cell = (cell != nullptr) ? *cell : t->position,
        .delay = (battle.shot_count - battle.volley_start) * combat_rules::shotSpacingMs,
        .missile = missileKind(*weapon),
    };

    if (shot.missile != Missile::None)
    {
        launchMissile(*game, *left, shot);
        return;
    }

    if ((weapon->flags & combat_rules::pulseMask) == combat_rules::pulseEffect)
    {
        launchPulsa(game, left, &shot);

        if (!shot.pulsa)
        {
            battle.shot_count--;
            return;
        }

        flyPulsa(session, shot);
    }
    else
    {
        const bool indirect = (weapon->flags & combat_rules::classMask) == combat_rules::indirectClass;
        projectVolley(session,
                      *left,
                      slot,
                      shot,
                      indirect ? aimBarrage(*game, *left, t, slot, shot) : resolveDirectShots(*game, *left, *t, slot, shot));
        battle.pending = (cell != nullptr) ? field_action::focusCell : battle.pending;
    }

    if (cell != nullptr)
    {
        *cell = shot.cell;
    }
}
