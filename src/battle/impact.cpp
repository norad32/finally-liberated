#include "battle/impact.hpp"
#include "battle/area_damage.hpp"
#include "battle/casualties.hpp"
#include "battle/combat_rules.hpp"
#include "battle/damage.hpp"
#include "battle/flight.hpp"
#include "battle/force_field.hpp"
#include "battle/geometry.hpp"
#include "battle/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace
{

constexpr int barragePauseMs = 10000;
constexpr int barrageShots = 7;
constexpr int impactHeight = 8;
constexpr int pushStep = 15;
constexpr int redirectHeight = 10;
constexpr int redirectDelayMs = 100;
constexpr int redirectSpread = 11;
constexpr int impactTries = 7;
constexpr int penetrationFactor = 15;
constexpr int penetrationScale = 10;

} // namespace

namespace
{

void startDrop(const Session & session, Projectile & shot, Unit & unit, bool squad)
{
    const combat::Point from = combat::tilePoint(session.map, shot.cell);
    const combat::Point to = combat::tilePoint(session.map, unit.position);
    shot.x = from.x;
    shot.y = from.y;
    shot.dx = to.x - from.x;
    shot.dy = to.y - from.y;

    if ((shot.dx == 0) && (shot.dy == 0))
    {
        shot.dx = shot.dy = 1;
    }

    shot.height = squad ? 0 : impactHeight;
    shot.steps = std::max(abs(shot.dx), abs(shot.dy)) / pushStep;
    shot.dropping = true;

    if (!squad)
    {
        unit.position.facing = board::standing(shot.landing_facing);
    }

    shot.angle = squad ? board::heading(unitFrame(&unit)) : shot.landing_facing;
    shot.drop_delay.fill(1);
}

} // namespace

bool combat::dropVictim(Game & game, Projectile * projectile, int elapsed)
{
    Session & session = game.session;
    Unit * unit = &session.units.at(projectile->target);

    if ((unit->flags & unit_flag::destroyed) != 0U)
    {
        return false;
    }

    const bool squad = (unit->flags & unit_flag::squad) != 0U;

    if (!projectile->dropping)
    {
        startDrop(session, *projectile, *unit, squad);
    }

    if (advanceDrop(unit, projectile, elapsed))
    {
        return true;
    }

    if (squad)
    {
        scatterSquadMembers(game.session, *unit, CosmeticRandom{game.rng});
        // The lookup expects a tile, but gets pixels.
        const Point point = combat::tilePoint(session.map, unit->position);

        if (Structure * structure = findDamageable(&session.map, point.x, point.y); structure != nullptr)
        {
            combat::collapse(game, structure);
        }

        combat::thinSquad(game, unit);
    }

    Battle & battle = *session.battle;
    const int before = battle.fallen_count;
    combat::impactLoss(game, unit, "lifta_land:1");

    if (!squad && ((unit->flags & unit_flag::aircraft) == 0U) && (battle.fallen_count > before))
    {
        // The fall moves in fixed steps and ends just short of the tile's centre.
        Fallen & wreck = battle.fallen.at(before);
        int height{};
        projectilePosition(projectile, projectile->steps, &wreck.x, &wreck.y, &height);
    }

    if (projectile->collision >= 0)
    {
        Unit * crushed = &session.units.at(projectile->collision);
        combat::impactLoss(game, crushed, "lifta_land:2");

        combat::removeAllMembers(game, crushed, true);
    }

    return false;
}

namespace
{

/* The redirected leg starts at the field, not at the gun. Direct fire skips the emitter
   before looking for a second field or a new victim. Area fire takes one step plus a
   separate scatter die. */
const Unit * strikeBystander(Game & game, Projectile & shot, combat::Point tile)
{
    Session & session = game.session;

    for (int i = 0; i < session.count; i++)
    {
        Unit * unit = &session.units.at(i);

        if (occupancyAt(unit, tile.x, tile.y, false, session.owner) == 0U)
        {
            continue;
        }

        shot.target = i;
        shot.land(combat::impact(game, nullptr, unit, shot.weapon, tile));
        shot.height = redirectHeight;
        return unit;
    }

    return nullptr;
}

struct Leg
{
    Position from;
    Position to;
};

Leg traceLeg(const Map & map, Dice dice, const Projectile & shot, int direction, int range)
{
    Leg leg{.from = shot.cell, .to = board::adjacent(shot.cell, direction)};

    if ((range >= 0) && (shot.area != 0))
    {
        int steps = 1 + (dice.roll("deflect_projectile:2") % redirectSpread);

        while ((steps--) != 0)
        {
            leg.to = board::adjacent(leg.to, direction);
        }
    }
    else if (range >= 0)
    {
        combat::Point field;

        for (int i = 0;
             (i < impactTries) && traceField(&map, leg.from.x, leg.from.y, leg.to.x, leg.to.y, &field.x, &field.y, true);
             i++)
        {
            leg.from = leg.to;
            leg.to = board::adjacent(leg.to, direction);
            range--;
        }

        leg.to = leg.from;

        for (int i = 0; i < range; i++)
        {
            leg.to = board::adjacent(leg.to, direction);
        }
    }

    leg.to = combat::clampToMap(map, leg.to);
    return leg;
}

// Returns false if the shot flies off without another target.
bool findRedirectTarget(Game & game, Projectile & shot, Leg & leg)
{
    const Map & map = game.session.map;

    if (shot.area != 0)
    {
        shot.cell = leg.to;
        shot.redirected = combat::coveredByField(&map, leg.to) && ((Dice{game.rng}.roll("deflect_projectile:3") % 3) != 0);
        return true;
    }

    combat::Point tile;

    if (traceField(&map, leg.from.x, leg.from.y, leg.to.x, leg.to.y, &tile.x, &tile.y, true))
    {
        leg.to = Position{.x = tile.x, .y = tile.y, .facing = 0};
        shot.redirected = (Dice{game.rng}.roll("deflect_projectile:4") % 3) != 0;
        return shot.redirected;
    }

    if (!traceField(&map, leg.from.x, leg.from.y, leg.to.x, leg.to.y, &tile.x, &tile.y, false))
    {
        return false;
    }

    const Unit * unit = strikeBystander(game, shot, tile);

    if (unit != nullptr)
    {
        leg.to = unit->position;
    }

    return unit != nullptr;
}

void releaseMiss(Battle & battle, Projectile & shot)
{
    battle.pending = field_action::idle;
    battle.delay = 0;
    battle.reacting = false;

    if (std::cmp_less(battle.trail_count, battle.trails.size()))
    {
        battle.trails.at(battle.trail_count++) = shot;
    }

    shot.remaining = 0;
}

} // namespace

void combat::redirectShot(Game & game, Projectile * projectile)
{
    Session & session = game.session;
    Battle & battle = *session.battle;
    Projectile & shot = *projectile;
    const Position origin = shot.cell;
    const Position muzzle = session.units.at(shot.source).position;
    const int direction = Dice{game.rng}.roll("deflect_projectile:1") % board::directions;
    const int range = shot.weapon->range - staggeredDistance(muzzle.x, muzzle.y, origin.x, origin.y);
    const Point from = combat::tilePoint(session.map, origin);
    shot.x = from.x;
    shot.y = from.y;
    shot.height = shot.frame = 0;
    shot.delay = redirectDelayMs;
    shot.redirected = false;

    Leg leg = traceLeg(game.session.map, Dice{game.rng}, shot, direction, range);
    const bool miss = (range < 0) || !findRedirectTarget(game, shot, leg);

    if (shot.redirected)
    {
        shot.target = combat::fieldSource(&session, leg.to, session.units.at(shot.source).target);
    }

    Point to = combat::tilePoint(session.map, leg.to);
    const int span = combat::longestSide(from, to);

    if (miss)
    {
        to = combat::extendRay(session.map, from, to);
        shot.land(combat::ImpactResult::None);
        shot.area = 0;
    }

    const int pending = battle.pending;
    const int delay = battle.delay;
    flight::fly(*session.battle, &shot, direction, to.x, to.y, span);

    if (miss)
    {
        releaseMiss(battle, shot);
    }
    else if (span <= combat_rules::shortSpan)
    {
        battle.pending = pending;
        battle.delay = delay;
    }
    else if ((shot.area != 0) && !shot.redirected)
    {
        battle.pending = field_action::focusCell;
        battle.area_focus = leg.to;
    }
}

namespace
{

void warpImpact(Game & game, const Projectile & shot)
{
    if (shot.target < 0)
    {
        return;
    }

    auto & unit = game.session.units.at(shot.target);

    if ((unit.flags & unit_flag::destroyed) != 0U)
    {
        return;
    }

    if ((unit.flags & unit_flag::titan) != 0U)
    {
        combat::absorbDamage(game, &unit, 0);
        combat::absorbDamage(game, &unit, 0);

        if (combat::absorbDamage(game, &unit, shot.payload))
        {
            game.events(battle_event::ArmourHit{.unitIndex = shot.target});
            return;
        }
    }

    combat::thinSquad(game, &unit);
    combat::impactLoss(game, &unit, "missile_flight:1");
}

bool barrageImpact(Game & game, Projectile & shot)
{
    auto & battle = *game.session.battle;
    const auto & map = game.session.map;
    battle.pending = shot.payload != 0 ? field_action::barrage : field_action::pause;
    battle.delay = shot.payload != 0 ? 0 : barragePauseMs;
    shot.area = barrageShots;
    combat::areaHit(game, &shot);

    if (shot.payload == 0)
    {
        return false;
    }

    shot.payload--;
    const int direction = Dice{game.rng}.roll("missile_flight:1") % board::directions;
    auto end = shot.cell;

    for (int i = 0; i < 3; i++)
    {
        end = board::adjacent(end, direction);
    }

    end = combat::clampToMap(map, end);
    int height = 0;
    projectilePosition(&shot, shot.frame, &shot.x, &shot.y, &height);
    shot.height = shot.endHeight = combat_rules::missileRise;
    shot.angle = direction;
    const combat::Point to = combat::tilePoint(map, end);
    shot.dx = to.x - shot.x;
    shot.dy = to.y - shot.y;
    shot.cell = end;
    shot.steps = (std::max(abs(shot.dx), abs(shot.dy)) / Projectile::flightStep) + 1;
    shot.remaining = 1;
    shot.frame = 0;
    return true;
}

void resolveImpact(Game & game, const Projectile & shot, Unit * target)
{
    Session & session = game.session;

    if (shot.result == combat::ImpactResult::Intercepted)
    {
        game.events(battle_event::ShieldHit{.unitIndex = session.unitIndex(target)});
        combat_effects::shieldHit(&game, target, shot.weapon, true);
    }
    else if (shot.result == combat::ImpactResult::Stopped)
    {
        game.events(battle_event::ArmourHit{.unitIndex = session.unitIndex(target)});

        if (penetrationFactor * shot.weapon->penetration / penetrationScale >
            combat::averageArmour(&session.units.at(shot.source), target))
        {
            int16_t & loss = session.armies.at(target->side).losses.at(target->detachment);
            loss = chargeLoss(loss, target, 3);
        }
    }
    else if (combat::absorbDamage(game, target, 1))
    {
        game.events(battle_event::ArmourHit{.unitIndex = session.unitIndex(target)});
    }
    else
    {
        combat::impactLoss(game, target, "resolve_projectile:1");
        const int members = ((target->flags & unit_flag::squad) != 0U) ? shot.hits : 1;

        for (int i = 1; i < members; i++)
        {
            combat::casualty(game, target, "resolve_projectile:2");
        }
    }
}

} // namespace

bool combat::resolveProjectile(Game & game, Projectile & shot)
{
    if (shot.missile == Missile::Vortex)
    {
        combat_effects::startVortex(game, shot);
        return false;
    }

    if (shot.missile == Missile::Warp)
    {
        warpImpact(game, shot);
        return false;
    }

    if (shot.missile != Missile::None)
    {
        return barrageImpact(game, shot);
    }

    if (shot.pulsa)
    {
        startPulse(&game, &shot);
        return false;
    }

    if (shot.area != 0)
    {
        combat::areaHit(game, &shot);
        return false;
    }

    if (shot.result == combat::ImpactResult::None)
    {
        return false;
    }

    auto & session = game.session;
    auto & target = session.units.at(shot.target);
    auto & battle = *session.battle;

    if (battle.pending != field_action::complete)
    {
        battle.pending = field_action::pause;
        battle.delay = combat_rules::pauseMs;
    }

    if ((target.flags & unit_flag::destroyed) == 0U)
    {
        resolveImpact(game, shot, &target);
    }

    return false;
}

namespace
{

void vortexLoss(Game & game, Unit & unit)
{
    // Vortex victims make the usual loss sound, but never roll a falling
    // direction or enter the saved wreck list. The burst has its own lifetime.
    const bool infantry = (unit.unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry;

    while (infantry && (combat_rules::survivors(&unit) > 1))
    {
        combat::removeMember(game, &unit, false);
        game.events(battle_event::MemberLost{.unitIndex = game.session.unitIndex(&unit)});
    }

    if (game.observeAttack != nullptr)
    {
        const char * site = "barrage_event:2";

        if (infantry)
        {
            site = "barrage_event:1";
        }
        else if ((unit.flags & unit_flag::titan) != 0U)
        {
            site = "barrage_event:3";
        }

        game.observeAttack(site, std::to_underlying(unit.id), unit.uses);
    }

    if ((unit.flags & unit_flag::destroyed) == 0U)
    {
        combat::removeMember(game, &unit, false);
        game.events(battle_event::MemberLost{.unitIndex = game.session.unitIndex(&unit)});
    }

    if (!infantry)
    {
        auto & battle = *game.session.battle;
        battle.vortexBursts.push_back(VortexBurst{
            .x = unit.position.x * board::tilePixels,
            .y = screenY(&game.session.map, unit.position),
            .animation = {.cycles = combat_rules::smokeCycles},
        });
        battle.burning++;
    }
}

void vortexHits(Game & game, Unit & titan, const Weapon * weapon)
{
    const int rolls = 1 + (Dice{game.rng}.roll("barrage_event:4") % 5);
    combat::Point point;

    for (int i = 0; i < rolls; i++)
    {
        const auto result = combat::impact(game, &titan, &titan, weapon, point);

        if (result == combat::ImpactResult::Intercepted)
        {
            game.events(battle_event::ShieldHit{.unitIndex = game.session.unitIndex(&titan)});
            combat_effects::shieldHit(&game, &titan, weapon, true);
        }
        else if (result == combat::ImpactResult::Penetrated)
        {
            if (combat::absorbDamage(game, &titan, 1))
            {
                game.events(battle_event::ArmourHit{.unitIndex = game.session.unitIndex(&titan)});
            }
            else
            {
                vortexLoss(game, titan);
            }
        }
    }
}

} // namespace

void combat_effects::vortexDamage(Game & game, const Pulse & field)
{
    auto & session = game.session;

    for (int i = 0; i < session.count; i++)
    {
        auto & unit = session.units.at(i);

        if (((unit.flags & unit_flag::inactive) != 0U) ||
            (staggeredDistance(unit.position.x, unit.position.y, field.center.x, field.center.y) + unit.altitude > 1))
        {
            continue;
        }

        if ((unit.flags & unit_flag::titan) == 0U)
        {
            vortexLoss(game, unit);
        }
        else
        {
            vortexHits(game, unit, field.weapon);
        }
    }
}
