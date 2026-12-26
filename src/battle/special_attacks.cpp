#include "battle/special_attacks.hpp"
#include "battle/casualties.hpp"
#include "battle/combat_rules.hpp"
#include "battle/damage.hpp"
#include "battle/flight.hpp"
#include "battle/geometry.hpp"
#include "battle/roll.hpp"
#include "battle/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include <algorithm>
#include <array>

namespace
{

constexpr int hitSpacingMs = 200;
constexpr int bottomMargin = 9;
constexpr int firstDelayMs = 100;
constexpr int beamSpacingMs = 320;

} // namespace

namespace
{

void misfire(Game & game, Unit & gun, const Weapon * weapon)
{
    if ((gun.flags & unit_flag::titan) != 0U)
    {
        return;
    }

    // The armour rolls count, but never save the gun.
    combat::Point point = combat::tilePoint(game.session.map, gun.position);
    static_cast<void>(combat::impact(game, &gun, &gun, weapon, point));
    combat::casualty(game, &gun, "special_attack:1");
}

void kickBack(Session & session, Unit & gun, int facing)
{
    const int back = board::opposite(facing);
    const Position dest = board::adjacent(gun.position, back);

    if ((mapCell(&session.map, dest.x, dest.y) != nullptr) && canLand(&session, &gun, dest.x, dest.y, back))
    {
        refreshStructures(&session, gun.position, dest);
        gun.position = gun.route.goal = dest;
        gun.reserved = gun.stripped = false;
    }
}

} // namespace

/* Kustom guns roll once for the volley. Each round aims at the marker again, but only a
   successful accuracy roll replaces the previous impact result. Each penetration gets its
   own callback. */
void combat::kustomVolley(Game & game, Unit * left, Unit * target, const Weapon * weapon)
{
    Session & session = game.session;
    Battle & battle = *session.battle;
    const int count = 1 + (combat::roll(game, "special_attack:1") % 10);

    if (count == 1)
    {
        misfire(game, *left, weapon);
        return;
    }

    const int facing = board::heading(left->position.facing);
    const auto & mount = left->unitType->offsets.front();
    const Point offset = combat::project(facing, {.x = mount.at(0), .y = mount.at(1)});
    const Point origin = combat::tilePoint(session.map, left->position);
    ImpactResult result = ImpactResult::None;

    for (int i = 0; i < count; i++)
    {
        Point aim = combat::tilePoint(session.map, target->position);

        if (combat::roll(game, "special_attack:9") % board::percent <= hitChance(&session, left, target, 0))
        {
            result = combat::impact(game, left, target, weapon, aim);
        }

        if (result == ImpactResult::None)
        {
            aim = combat::extendRay(session.map, origin, aim);
        }

        Projectile & shot = battle.shots.at(battle.shot_count++);
        shot = Projectile{
            .weapon = weapon,
            .source = session.unitIndex(left),
            .target = session.unitIndex(target),
            .cell = target->position,
            .x = origin.x + offset.x,
            .y = origin.y + offset.y - mount.at(2),
            .delay = (result != ImpactResult::None) ? hitSpacingMs * i : 1,
            .height = mount.at(2),
        };
        shot.land(result);
        flight::fly(&battle, &shot, facing, aim.x, aim.y, combat::longestSide({.x = shot.x, .y = shot.y}, aim));
    }

    // The shots start above the old cell even after a freestanding gun kicks back.
    if ((left->flags & unit_flag::titan) == 0U)
    {
        kickBack(session, *left, facing);
    }
}

namespace
{

/* The two rings are centered on the lifted unit but indexed by the shooter's parity. The
   last lookup survives an empty search. */
const Unit * landingVictim(Game & game, const Unit * attacker, const Unit * target)
{
    const Session * session = &game.session;
    std::array<const Unit *, combat_rules::outerCells> options{};
    const Unit * victim = nullptr;
    int count = 0;

    for (int i = 0; i < combat_rules::outerCells; i++)
    {
        const Position tile = ringCell(target->position, binary::parity(attacker->position.x), i);
        victim = routeBlocker(session, target, tile.x, tile.y);

        if ((victim == nullptr) || ((victim->flags & unit_flag::inactive) != 0U) || (victim->detachment < 0) ||
            !hostile(*session, victim->side, attacker->side) ||
            (combat::protection(victim->unitType, 1, 0) > combat::protection(target->unitType, 1, 0)))
        {
            continue;
        }

        options.at(count++) = victim;
    }

    if (count == 0)
    {
        return victim;
    }

    return options.at(count == 1 ? 0 : combat::roll(game, "special_attack:2") % count);
}

Position scatterLanding(Game & game, const Unit & victim)
{
    const Session & session = game.session;
    int steps = 1 + (combat::roll(game, "special_attack:4") % 3);
    const int direction = combat::roll(game, "special_attack:5") % board::directions;
    Position dest = victim.position;

    while ((steps--) != 0)
    {
        dest = board::adjacent(dest, direction);
    }

    dest.x = std::clamp(dest.x, 0, session.map.width - 1);
    dest.y = std::clamp(dest.y, 0, session.map.height - bottomMargin);
    return canLand(&session, &victim, dest.x, dest.y, direction) ? dest : victim.position;
}

struct Drop
{
    Position cell{};
    int collision{-1};
};

Drop chooseDrop(Game & game, const Unit & attacker, const Unit & victim)
{
    const Unit * other = landingVictim(game, &attacker, &victim);

    if ((other != nullptr) && (combat::roll(game, "special_attack:3") % 3 == 0))
    {
        Position cell = victim.position;
        cell.x = other->position.x;
        cell.y = other->position.y;
        return {.cell = cell, .collision = game.session.unitIndex(other)};
    }

    return {.cell = scatterLanding(game, victim)};
}

} // namespace

/* Choose the destination at launch. Only the last beam transfers the drop to the victim; a
   missed beam just crosses the original cell. */
void combat::liftAttack(Game & game, const Unit * left, Unit * t, const Weapon * weapon, int previous)
{
    Session & session = game.session;
    Battle & battle = *session.battle;
    const int kind = unit_type_flag::kind((previous < 0 ? t : &session.units.at(previous))->unitType->flags);

    if ((kind == unit_kind::titan) || (t->detachment < 0))
    {
        return;
    }

    const Position start = left->position;
    const Position target = t->position;
    Drop drop;
    int beams = 1;
    int facing = board::heading(unitFrame(t));
    const bool hit = combat::roll(game, "special_attack:7") % board::dieSides <= ((kind == 4) || (kind == 6) ? 1 : 2);

    if (hit)
    {
        drop = chooseDrop(game, *left, *t);
        t->position = t->route.goal = drop.cell;
        t->stripped = false;
        facing = board::heading(facing + (((combat::roll(game, "special_attack:6") % 2) != 0) ? 1 : -1));
        beams = std::clamp(staggeredDistance(start.x, start.y, target.x, target.y) / 2, 2, combat_rules::burstLimit);
    }

    const int angle = tileDirection(start.x, start.y, target.x, target.y, 0);
    const auto & mount = left->unitType->offsets.front();
    const Point offset = combat::project(board::heading(start.facing), {.x = mount.at(0), .y = mount.at(1)});
    const Point muzzle = combat::tilePoint(session.map, start);
    const Point from{.x = muzzle.x + offset.x, .y = muzzle.y + offset.y - mount.at(2)};
    const Point aim = combat::tilePoint(session.map, target);

    for (int i = 0; i < beams; i++)
    {
        Projectile & shot = battle.shots.at(battle.shot_count++);
        shot = Projectile{
            .weapon = weapon,
            .source = session.unitIndex(left),
            .target = session.unitIndex(t),
            .cell = target,
            .x = from.x,
            .y = from.y,
            .delay = firstDelayMs + (beamSpacingMs * i),
            .height = mount.at(2),
            .collision = drop.collision,
            .landing_facing = facing,
            .missed_beam = !hit,
            .first_beam = hit && (i == 0),
            .lift = hit && (i == beams - 1),
        };
        flight::fly(&battle, &shot, angle, aim.x, aim.y, combat::longestSide(from, aim));
    }
}
