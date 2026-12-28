#include "battle/combat/impact.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/deflector_shield.hpp"
#include "battle/combat/flight.hpp"
#include "battle/map/sight.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int redirectHeight = 10;
constexpr int redirectDelayMs = 100;
constexpr int redirectSpread = 11;
constexpr int impactTries = 7;

/* The redirected leg starts at the deflector shield, not at the gun. Direct fire skips the emitter
   before looking for a second deflector shield or a new victim. Area fire takes one step plus a
   separate scatter die. */
const Unit * hitBystander(BattleGame & game, Projectile & shot, TilePosition tile)
{
    Battlefield & battlefield = game.battlefield;

    for (int i = 0; i < battlefield.count; i++)
    {
        Unit & unit = battlefield.units.at(i);

        if (occupancyAt(unit, tile.column, tile.row, false, battlefield.viewer) == 0U)
        {
            continue;
        }

        shot.target = i;
        shot.land(combat::impact(game, nullptr, unit, *shot.weapon).result);
        shot.flight.height = redirectHeight;
        return &unit;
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
    Leg leg{.from = shot.tile, .to = board::adjacent(shot.tile, direction)};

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
        for (int i = 0; (i < impactTries) && traceShotObstruction(map, leg.from, leg.to, true); i++)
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

bool findRedirectTarget(BattleGame & game, Projectile & shot, Leg & leg)
{
    const Map & map = game.battlefield.map;

    if (shot.area != 0)
    {
        shot.tile = leg.to;
        shot.redirected =
            combat::coveredByDeflectorShield(map, leg.to) && ((Dice{game.random}.roll("deflect_projectile:3") % 3) != 0);
        return true;
    }

    if (const auto shieldTile = traceShotObstruction(map, leg.from, leg.to, true))
    {
        leg.to = Position{.x = shieldTile->column, .y = shieldTile->row};
        shot.redirected = (Dice{game.random}.roll("deflect_projectile:4") % 3) != 0;
        return shot.redirected;
    }

    const auto occupied = traceShotObstruction(map, leg.from, leg.to, false);

    if (!occupied)
    {
        return false;
    }

    const Unit * unit = hitBystander(game, shot, *occupied);

    if (unit != nullptr)
    {
        leg.to = unit->position;
    }

    return unit != nullptr;
}

void releaseMiss(Battle & battle, Projectile & shot)
{
    battle.activity.stop();
    battle.reacting = false;

    weapon::leaveTrail(battle, shot);
    shot.flight.remaining = 0;
}

} // namespace

void combat::redirectShot(BattleGame & game, Projectile & projectile)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    Projectile & shot = projectile;
    const Position origin = shot.tile;
    const Position muzzle = battlefield.units.at(shot.source).position;
    const int direction = Dice{game.random}.roll("deflect_projectile:1") % board::directions;
    const int range = shot.weapon->range - staggeredDistance(muzzle, origin);
    const Pixel from = combat::tilePoint(battlefield.map, origin);
    Flight & flight = shot.flight;
    flight.x = from.x;
    flight.y = from.y;
    flight.height = flight.frame = 0;
    flight.delay = redirectDelayMs;
    shot.redirected = false;

    Leg leg = traceLeg(game.battlefield.map, Dice{game.random}, shot, direction, range);
    const bool miss = (range < 0) || !findRedirectTarget(game, shot, leg);

    if (shot.redirected)
    {
        shot.target = combat::deflectorShieldSource(battlefield, leg.to, battlefield.units.at(shot.source).target);
    }

    Pixel to = combat::tilePoint(battlefield.map, leg.to);
    const int span = combat::longestSide(from, to);

    if (miss)
    {
        to = combat::extendRay(battlefield.map, from, to);
        shot.land(combat::ImpactResult::None);
        shot.area = 0;
    }

    const BattleActivityState before = battle.activity;
    weapon::fly(*battlefield.battle, shot, direction, to.x, to.y, span);

    if (miss)
    {
        releaseMiss(battle, shot);
    }
    else if (span <= combat::shortSpan)
    {
        battle.activity.resume(before);
    }
    else if ((shot.area != 0) && !shot.redirected)
    {
        battle.activity.followToTile();
        battle.areaFocus = leg.to;
    }
}
