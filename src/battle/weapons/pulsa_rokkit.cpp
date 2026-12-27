#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/field_tiles.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdlib>

namespace
{

constexpr int finalState = 5;
constexpr int minimumRange = 12;
constexpr int rangeDivisor = 7;
constexpr int edgeLimit = 67;
constexpr int longPauseMs = 850;
constexpr int shortPauseMs = 300;
constexpr int pixelsPerStep = 15;
constexpr int vehicleHeight = 8;
constexpr int pulseRows = 32;
constexpr int pulseColumns = 16;
constexpr int outerRoll = 5;

void tracePulse(Dice dice, Projectile & projectile, const Map & map, Position & end, int range, int & direction)
{
    int distance = minimumRange;

    for (int i = 0; i < 2 * (range - minimumRange) / rangeDivisor; i++)
    {
        distance += (dice.roll("launch_special:1") % board::dieSides) + 1;
    }

    if (distance < range)
    {
        direction = board::opposite(direction);
    }

    for (int i = abs(range - distance); i != 0; i--)
    {
        const int y = end.y + step_y.at(binary::parity(end.x)).at(direction);

        if ((y < -1) || (y > map.height - weapon::bottomMargin))
        {
            break;
        }

        end.y = y;
        const int x = end.x + step_x.at(direction);

        if ((x < 0) || (x >= map.width))
        {
            break;
        }

        end.x = x;
    }

    if (((dice.roll("launch_special:5") % 3) != 0) || weapon::inPulse(map, end))
    {
        dice.roll("launch_special:6");
        dice.roll("launch_special:7");
        int d = binary::masked(dice.roll("launch_special:8"), board::directionMask);

        for (int n = map.width + map.height; (n != 0) && weapon::inPulse(map, end); n--)
        {
            if (end.y < 2)
            {
                d = 4;
            }
            else if (end.y > edgeLimit)
            {
                d = 0;
            }

            if (end.x < 2)
            {
                d = 2;
            }
            else if (end.x > edgeLimit)
            {
                d = board::west;
            }

            end = board::adjacent(end, d);
        }
    }

    if (end.x < 0)
    {
        end.x = 0, projectile.clipped = true;
    }

    if (end.x >= map.width)
    {
        end.x = map.width - 1, projectile.clipped = true;
    }

    if (end.y < -1)
    {
        end.y = -1, projectile.clipped = true;
    }
}

/* Use the blast column's parity even after the moving unit crosses into a different
   column. */
void displace(Battlefield & battlefield, Dice dice, const Pulse & pulse, int index, int distance, int reach)
{
    static constexpr std::array<int, 24> dx = {
        {0, -1, 1, 1, 0, 2, 2, 1, 1, 1, 2, 0, 0, 1, -1, -1, -1, -2, -2, -1, -1, -1, -2, 0},
    };
    static constexpr std::array<std::array<int, 24>, 2> dy = {
        {
            {-1, 0, 0, 0, -1, 0, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, -1},
            {-1, -1, -1, -1, -1, 0, 0, -1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, -1, 0, -1, 0, -1},
        },
    };
    const Map & map = battlefield.map;
    Unit & unit = battlefield.units.at(index);
    const Position position = pulse.center;
    const Position start = unit.position;
    const int d = sameTile(start, position) ? dice.roll("impact_event:2") % 8
                                            : tileDirection(position.x, position.y, start.x, start.y, 0);
    const int variant = (d * 3) + (dice.roll("impact_event:3") % 3);
    bool fixed = unit.isTitan();

    while (!fixed && (staggeredDistance(position, unit.position) <= reach))
    {
        Position next = unit.position;
        next.x += dx.at(variant);
        next.y += dy.at(binary::parity(position.x)).at(variant);
        next = combat::clampToMap(map, next);

        if (sameTile(next, unit.position) || !canLand(battlefield, unit, next.x, next.y, d))
        {
            fixed = true;
            break;
        }

        unit.position = next;
    }

    unit.route.goal = unit.position;
    Push & push = battlefield.battle->pushes.at(index);

    if (push.weapon == nullptr)
    {
        battlefield.battle->pushCount++;
    }

    push = Push{
        .weapon = pulse.weapon,
        .state = pulse.state,
        .distance = distance,
        .pause = (pulse.state == 0) || (pulse.state == finalState) ? longPauseMs : shortPauseMs,
    };
    Projectile & motion = push.motion;
    motion.cell = start;
    motion.x = start.x * board::tilePixels;
    motion.y = screenY(map, start);
    motion.dx = (unit.position.x * board::tilePixels) + static_cast<int>(fixed) - motion.x;
    motion.dy = screenY(map, unit.position) + static_cast<int>(fixed) - motion.y;
    motion.steps = (abs(motion.dx) > abs(motion.dy) ? abs(motion.dx) : abs(motion.dy)) / pixelsPerStep;
    motion.pulsa = true;
    motion.height = unit.isSquad() ? 0 : vehicleHeight;
    push.hit = dice.roll("impact_event:4");
    push.impactRoll = dice.roll("impact_event:5");
    push.heading = board::heading(unitFrame(unit));

    if (!unit.isTitan())
    {
        push.heading = binary::masked((push.heading + ((binary::parity(dice.roll("impact_event:6")) != 0) ? 1 : -1)),
                                      board::directionMask);
    }

    motion.angle = unit.isSquad() ? board::heading(unitFrame(unit)) : push.heading;
}

void throwWreck(Fallen & wreck, const Unit & unit, const Push & push)
{
    const Pixel end = projectilePosition(push.motion, push.motion.steps).point;
    wreck.x = end.x;
    wreck.y = end.y;
    wreck.frame =
        board::withHeading(board::wreck, board::heading(wreck.frame + push.heading - board::heading(unit.position.facing)));
}

void resolvePush(BattleGame & game, Unit & unit, const Push & push, int rolls, bool crushed)
{
    const Battle & battle = *game.battlefield.battle;

    while ((rolls--) != 0)
    {
        const auto hit = crushed ? combat::ImpactResult::Penetrated : combat::impact(game, nullptr, unit, *push.weapon).result;

        if (hit == combat::ImpactResult::Intercepted)
        {
            game.events(battle_event::ShieldHit{.unitIndex = game.battlefield.unitIndex(unit)});
            combat::shieldHit(game, unit, *push.weapon, true);
        }
        else if ((hit == combat::ImpactResult::Penetrated) && !crushed && combat::absorbDamage(game, unit, 1))
        {
            game.events(battle_event::ArmourHit{.unitIndex = game.battlefield.unitIndex(unit)});
        }
        else if (hit == combat::ImpactResult::Penetrated)
        {
            const int before = battle.fallenCount;
            combat::impactLoss(game, unit, crushed ? "land_push:1" : "land_push:2");

            if (!unit.isSquad() && (battle.fallenCount > before))
            {
                throwWreck(game.battlefield.battle->fallen.at(before), unit, push);
            }

            return;
        }
    }
}

} // namespace

/* Roll distance first, then scatter. The Pulsa shift by four always clears the scatter
   length, but all three draws still occur. */
void launchPulsa(BattleGame & game, Unit & unit, Projectile & projectile)
{
    const Map & map = game.battlefield.map;
    const Position from = unit.position;
    Position end = projectile.cell;
    const int range = staggeredDistance(from, end);

    if (range < minimumRange)
    {
        unit.uses = binary::masked((unit.uses + weapon_bank::cost(2)), weapon_bank::all);
        return;
    }

    int direction = tileDirection(from.x, from.y, end.x, end.y, 0);
    tracePulse(Dice{game.rng}, projectile, map, end, range, direction);

    if (end.y > map.height - weapon::bottomMargin)
    {
        end.y = map.height - weapon::bottomMargin, projectile.clipped = true;
    }

    projectile.cell = end;
    projectile.angle = tileDirection(from.x, from.y, end.x, end.y, direction);
    projectile.x = from.x * board::tilePixels;
    projectile.y = screenY(map, from);
    projectile.dx = (end.x * board::tilePixels) - projectile.x;

    if (projectile.dx == 0)
    {
        projectile.dx++;
    }

    projectile.dy = screenY(map, end) - projectile.y;
    projectile.pulsa = true;
    projectile.height = weapon::launchHeight;
    projectile.delay = weapon::delayMs;
}

// Returns false if the target is too close.
bool weapon::launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot)
{
    launchPulsa(game, unit, shot);

    if (!shot.pulsa)
    {
        return false;
    }

    const Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Pixel from{.x = shot.x, .y = shot.y};
    Pixel to{.x = shot.x + shot.dx, .y = shot.y + shot.dy};
    const int span = combat::longestSide(from, to);

    if (shot.clipped)
    {
        to = combat::extendRay(battlefield.map, from, to);
    }

    weapon::fly(*battlefield.battle, shot, shot.angle, to.x, to.y, span);
    shot.steps = (combat::longestSide(from, to) / Projectile::pulseStep) + 1;
    battle.phase.followToTile(battle.timing.missiles.at(shot.sheet).flight.at(shot.angle).ms.front() *
                              ((span / Projectile::pulseStep) + 1) / 2);
    battle.areaFocus = shot.cell;
    return true;
}

void startPulse(BattleGame & game, const Projectile & shot)
{
    Battle * battle = game.battlefield.battle.get();
    battle->phase.pause(weapon::startDelayMs);

    if (shot.clipped || (battle->pulseCount == pulseRows * pulseColumns))
    {
        return;
    }

    const int d = shot.angle;
    Pulse & pulse = battle->pulses.at(battle->pulseCount++);
    pulse = Pulse{
        .weapon = shot.weapon,
        .center = shot.cell,
        .owner = game.battlefield.turn,
        .state = Dice{game.rng}.roll("pulsa_launch:1") % board::dieSides,
        .radius = 1,
        .direction = d,
        .action = (binary::masked(d, 3U) == 0) ? 3 : 1 + static_cast<int>(d >= 4),
    };
    pulse.snapshot.terrain.fill(board::fieldTerrain);
    pulse.snapshot.height.fill(board::fieldTerrain);
}

void markPulseNeighbors(Map & map, Position center)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        weapon::markPulse(map, ringCell(center, binary::parity(center.x), d));
    }
}

void weapon::detonatePulsa(BattleGame & game, Pulse & pulse)
{
    Battlefield & battlefield = game.battlefield;
    const int reach = pulse.radius + static_cast<int>(pulse.state == 5);
    const Position position = pulse.center;
    weapon::snapshot(battlefield.map, pulse.center, pulse.snapshot, true);
    weapon::snapshot(battlefield.map, pulse.center, pulse.snapshot, false);

    for (int i = 0; i < battlefield.count; i++)
    {
        const Unit & unit = battlefield.units.at(i);

        if (!unit.isActive())
        {
            continue;
        }

        const int distance = staggeredDistance(position, unit.position) + unit.altitude;

        if (distance <= reach)
        {
            displace(battlefield, Dice{game.rng}, pulse, i, distance, reach);
        }
    }

    if (!pulse.marked)
    {
        weapon::markPulse(battlefield.map, position);
    }

    pulse.marked = true;

    if (reach == 2)
    {
        markPulseNeighbors(battlefield.map, position);
    }

    pulse.phase = PulsePhase::Expanding;

    const int movingAction = pulse.state == finalState ? finalState : 0;
    pulse.action = pulse.state == 0 ? 4 : movingAction;
    pulse.frame = pulse.delay = 0;
}

void pulseDamage(BattleGame & game, const Pulse & pulse)
{
    combat::damageGround(game, pulse.center, binary::signExtend(pulse.weapon->penetration), pulse.radius);
}

bool weapon::finishExpandingPulsa(BattleGame & game, Pulse & pulse)
{
    pulseDamage(game, pulse);

    if ((pulse.state == 0) || (pulse.state == finalState))
    {
        weapon::snapshot(game.battlefield.map, pulse.center, pulse.snapshot, false);
        return false;
    }

    pulse.radius = 2;
    pulse.state = Dice{game.rng}.roll("impact_event:1") % finalState;
    pulse.phase = PulsePhase::Settling;
    return true;
}

/* Use the two rolls saved at displacement, but resolve armour on landing. A final pulse
   destroys ordinary units outright. */
void landPush(BattleGame & game, Unit & unit, const Push & push)
{
    const bool final = push.state == 5;
    const bool outer = final && (push.distance >= 3);
    const bool titan = final && !outer && unit.isTitan();
    constexpr int titanRolls = 6;
    int rolls = titan ? titanRolls : push.state + 1;

    if (outer)
    {
        rolls = static_cast<int>(push.hit % outerRoll > 1);
    }

    if (unit.isSquad())
    {
        scatterSquadMembers(game.battlefield, unit, CosmeticRandom{game.rng});

        if (!final && (binary::parity(push.impactRoll) == 0))
        {
            rolls = 0;
        }
        else if (!outer && (!final || (unit.unitType->unitClass() == UnitClass::Infantry)))
        {
            combat::thinSquad(game, unit);
            combat::casualty(game, unit, "land_push:3");
            return;
        }
    }

    resolvePush(game, unit, push, rolls, final && !outer && !titan);
}
