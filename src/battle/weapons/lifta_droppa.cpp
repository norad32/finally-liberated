#include "battle/board/occupancy.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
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

/* The two rings are centered on the lifted unit but indexed by the shooter's parity. The
   last lookup survives an empty search. */
const Unit * landingVictim(const Battlefield & battlefield, Dice dice, const Unit & attacker, const Unit & target)
{
    std::array<const Unit *, combat::outerCells> options{};
    const Unit * victim = nullptr;
    int count = 0;

    for (int i = 0; i < combat::outerCells; i++)
    {
        const Position tile = ringCell(target.position, binary::parity(attacker.position.x), i);
        victim = routeBlocker(battlefield, target, tile.x, tile.y);

        if ((victim == nullptr) || !victim->isActive() || (victim->detachment < 0) ||
            !hostile(battlefield, victim->side, attacker.side) ||
            (combat::protection(*victim->unitType, 1, 0) > combat::protection(*target.unitType, 1, 0)))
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

Position scatterLanding(const Battlefield & battlefield, Dice dice, const Unit & victim)
{
    int steps = 1 + (dice.roll("special_attack:4") % 3);
    const int direction = dice.roll("special_attack:5") % board::directions;
    Position dest = victim.position;

    while ((steps--) != 0)
    {
        dest = board::adjacent(dest, direction);
    }

    dest.x = std::clamp(dest.x, 0, battlefield.map.width - 1);
    dest.y = std::clamp(dest.y, 0, battlefield.map.height - bottomMargin);
    return canLand(battlefield, victim, dest.x, dest.y, direction) ? dest : victim.position;
}

struct Landing
{
    Position cell{};
    int collision{-1};
};

Landing chooseLanding(const Battlefield & battlefield, Dice dice, const Unit & attacker, const Unit & victim)
{
    const Unit * other = landingVictim(battlefield, dice, attacker, victim);

    if ((other != nullptr) && (dice.roll("special_attack:3") % 3 == 0))
    {
        Position cell = victim.position;
        cell.x = other->position.x;
        cell.y = other->position.y;
        return {.cell = cell, .collision = battlefield.unitIndex(*other)};
    }

    return {.cell = scatterLanding(battlefield, dice, victim)};
}

void startDrop(const Battlefield & battlefield, Projectile & shot, Unit & unit, bool squad)
{
    const Pixel from = combat::tilePoint(battlefield.map, shot.cell);
    const Pixel to = combat::tilePoint(battlefield.map, unit.position);
    Flight & flight = shot.flight;
    const int landingFacing = std::get<LiftBeam>(shot.data).landingFacing;
    flight.x = from.x;
    flight.y = from.y;
    flight.dx = to.x - from.x;
    flight.dy = to.y - from.y;

    if ((flight.dx == 0) && (flight.dy == 0))
    {
        flight.dx = flight.dy = 1;
    }

    flight.height = squad ? 0 : impactHeight;
    flight.endHeight = 2 * flight.height;
    flight.travelStep = Flight::dropStep;
    flight.steps = std::max(abs(flight.dx), abs(flight.dy)) / flight.travelStep;

    if (!squad)
    {
        unit.position.facing = board::standing(landingFacing);
    }

    flight.angle = squad ? board::heading(unitFrame(unit)) : landingFacing;
}

} // namespace

/* Choose the destination at launch. Only the last beam transfers the drop to the victim; a
   missed beam just crosses the original cell. */
void weapon::fireLifta(BattleGame & game, const Unit & attacker, Unit & victim, const Weapon & weapon, int previous)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const UnitClass unitClass = (previous < 0 ? &victim : &battlefield.units.at(previous))->unitType->unitClass();

    if ((unitClass == UnitClass::Titan) || (victim.detachment < 0))
    {
        return;
    }

    const Position start = attacker.position;
    const Position targetTile = victim.position;
    Landing landing;
    int beams = 1;
    int facing = board::heading(unitFrame(victim));
    const bool hit = Dice{game.rng}.roll("special_attack:7") % board::dieSides <=
                     ((unitClass == UnitClass::Walker) || (unitClass == UnitClass::SuperHeavy) ? 1 : 2);

    if (hit)
    {
        landing = chooseLanding(battlefield, Dice{game.rng}, attacker, victim);
        victim.position = victim.route.goal = landing.cell;
        victim.stripped = false;
        facing = board::heading(facing + (((Dice{game.rng}.roll("special_attack:6") % 2) != 0) ? 1 : -1));
        beams = std::clamp(staggeredDistance(start, targetTile) / 2, 2, combat::burstLimit);
    }

    const int angle = tileDirection(start.x, start.y, targetTile.x, targetTile.y, 0);
    const Pixel offset = weapon::mountOffset(attacker, 0, board::heading(start.facing));
    const Pixel muzzle = combat::tilePoint(battlefield.map, start);
    const Pixel from{.x = muzzle.x + offset.x, .y = muzzle.y + offset.y};
    const Pixel aim = combat::tilePoint(battlefield.map, targetTile);

    for (int i = 0; i < beams; i++)
    {
        Projectile & shot = battle.shots.at(battle.shotCount++);
        shot = Projectile{
            .weapon = &weapon,
            .source = battlefield.unitIndex(attacker),
            .target = battlefield.unitIndex(victim),
            .cell = targetTile,
            .flight =
                {
                    .x = from.x,
                    .y = from.y,
                    .delay = firstDelayMs + (beamSpacingMs * i),
                    .height = attacker.unitType->offsets.front().at(2),
                },
            .data =
                LiftBeam{
                    .missed = !hit,
                    .first = hit && (i == 0),
                    .last = hit && (i == beams - 1),
                    .collision = landing.collision,
                    .landingFacing = facing,
                },
        };
        weapon::fly(*battlefield.battle, shot, angle, aim.x, aim.y, combat::longestSide(from, aim));
    }
}

bool weapon::dropVictim(BattleGame & game, Projectile & projectile, int elapsed)
{
    Battlefield & battlefield = game.battlefield;
    Unit & unit = battlefield.units.at(projectile.target);

    if (unit.isDestroyed())
    {
        return false;
    }

    const bool squad = unit.isSquad();

    auto & beam = std::get<LiftBeam>(projectile.data);

    if (!beam.drop)
    {
        startDrop(battlefield, projectile, unit, squad);
        beam.drop.emplace();
    }

    if (advanceDrop(unit, projectile.flight, *beam.drop, elapsed))
    {
        return true;
    }

    if (squad)
    {
        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});
        // As in the original, the search takes the pixels for a column and a row.
        const Pixel point = combat::tilePoint(battlefield.map, unit.position);
        const Tile mistaken{.column = point.x, .row = point.y};

        if (Structure * structure = findDamageable(battlefield.map, mistaken.column, mistaken.row); structure != nullptr)
        {
            combat::collapse(game, structure);
        }

        combat::thinSquad(game, unit);
    }

    Battle & battle = *battlefield.battle;
    const int before = battle.fallenCount;
    combat::impactLoss(game, unit, "lifta_land:1");

    if (!squad && !unit.isAircraft() && (battle.fallenCount > before))
    {
        // The fall moves in fixed steps and ends just short of the tile's centre.
        Fallen & wreck = battle.fallen.at(before);
        const Pixel end = projectilePosition(projectile.flight, projectile.flight.steps).point;
        wreck.x = end.x;
        wreck.y = end.y;
    }

    if (beam.collision >= 0)
    {
        Unit & crushed = battlefield.units.at(beam.collision);
        combat::impactLoss(game, crushed, "lifta_land:2");

        combat::removeAllMembers(game, crushed, true);
    }

    return false;
}
