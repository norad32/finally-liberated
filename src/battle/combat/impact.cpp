#include "battle/combat/impact.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/force_field.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/phase.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <utility>

namespace
{

constexpr int redirectHeight = 10;
constexpr int redirectDelayMs = 100;
constexpr int redirectSpread = 11;
constexpr int impactTries = 7;

} // namespace

namespace
{

/* The redirected leg starts at the field, not at the gun. Direct fire skips the emitter
   before looking for a second field or a new victim. Area fire takes one step plus a
   separate scatter die. */
const Unit * strikeBystander(BattleGame & game, Projectile & shot, combat::Point tile)
{
    MatchState & session = game.session;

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
bool findRedirectTarget(BattleGame & game, Projectile & shot, Leg & leg)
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
    battle.phase.stop();
    battle.reacting = false;

    if (std::cmp_less(battle.trail_count, battle.trails.size()))
    {
        battle.trails.at(battle.trail_count++) = shot;
    }

    shot.remaining = 0;
}

} // namespace

void combat::redirectShot(BattleGame & game, Projectile * projectile)
{
    MatchState & session = game.session;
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

    const BattlePhase before = battle.phase;
    flight::fly(*session.battle, &shot, direction, to.x, to.y, span);

    if (miss)
    {
        releaseMiss(battle, shot);
    }
    else if (span <= combat_rules::shortSpan)
    {
        battle.phase.resume(before);
    }
    else if ((shot.area != 0) && !shot.redirected)
    {
        battle.phase.followToTile();
        battle.area_focus = leg.to;
    }
}
