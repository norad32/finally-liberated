#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/travel_cost.hpp"
#include "battle/weapons/effects.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>

namespace
{

constexpr int bottomMargin = 9;
constexpr int firstDelayMs = 100;
constexpr int beamSpacingMs = 320;
constexpr int impactHeight = 8;
constexpr int pushStep = 15;

/* The two rings are centered on the lifted unit but indexed by the shooter's parity. The
   last lookup survives an empty search. */
const Unit * landingVictim(const MatchState & session, Dice dice, const Unit * attacker, const Unit * target)
{
    std::array<const Unit *, combat_rules::outerCells> options{};
    const Unit * victim = nullptr;
    int count = 0;

    for (int i = 0; i < combat_rules::outerCells; i++)
    {
        const Position tile = ringCell(target->position, binary::parity(attacker->position.x), i);
        victim = routeBlocker(&session, target, tile.x, tile.y);

        if ((victim == nullptr) || ((victim->flags & unit_flag::inactive) != 0U) || (victim->detachment < 0) ||
            !hostile(session, victim->side, attacker->side) ||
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

    return options.at(count == 1 ? 0 : dice.roll("special_attack:2") % count);
}

Position scatterLanding(const MatchState & session, Dice dice, const Unit & victim)
{
    int steps = 1 + (dice.roll("special_attack:4") % 3);
    const int direction = dice.roll("special_attack:5") % board::directions;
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

Drop chooseDrop(const MatchState & session, Dice dice, const Unit & attacker, const Unit & victim)
{
    const Unit * other = landingVictim(session, dice, &attacker, &victim);

    if ((other != nullptr) && (dice.roll("special_attack:3") % 3 == 0))
    {
        Position cell = victim.position;
        cell.x = other->position.x;
        cell.y = other->position.y;
        return {.cell = cell, .collision = session.unitIndex(other)};
    }

    return {.cell = scatterLanding(session, dice, victim)};
}

void startDrop(const MatchState & session, Projectile & shot, Unit & unit, bool squad)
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

/* Choose the destination at launch. Only the last beam transfers the drop to the victim; a
   missed beam just crosses the original cell. */
void weapon_effects::fireLifta(BattleGame & game, const Unit * left, Unit * t, const Weapon * weapon, int previous)
{
    MatchState & session = game.session;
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
    const bool hit = Dice{game.rng}.roll("special_attack:7") % board::dieSides <= ((kind == 4) || (kind == 6) ? 1 : 2);

    if (hit)
    {
        drop = chooseDrop(session, Dice{game.rng}, *left, *t);
        t->position = t->route.goal = drop.cell;
        t->stripped = false;
        facing = board::heading(facing + (((Dice{game.rng}.roll("special_attack:6") % 2) != 0) ? 1 : -1));
        beams = std::clamp(staggeredDistance(start.x, start.y, target.x, target.y) / 2, 2, combat_rules::burstLimit);
    }

    const int angle = tileDirection(start.x, start.y, target.x, target.y, 0);
    const auto & mount = left->unitType->offsets.front();
    const combat::Point offset = combat::project(board::heading(start.facing), {.x = mount.at(0), .y = mount.at(1)});
    const combat::Point muzzle = combat::tilePoint(session.map, start);
    const combat::Point from{.x = muzzle.x + offset.x, .y = muzzle.y + offset.y - mount.at(2)};
    const combat::Point aim = combat::tilePoint(session.map, target);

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
        flight::fly(*session.battle, &shot, angle, aim.x, aim.y, combat::longestSide(from, aim));
    }
}

bool weapon_effects::dropVictim(BattleGame & game, Projectile * projectile, int elapsed)
{
    MatchState & session = game.session;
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
        const combat::Point point = combat::tilePoint(session.map, unit->position);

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
