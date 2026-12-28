#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/board/travel_cost.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/losses.hpp"
#include "battle/weapons/moving_barrage_tiles.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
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
constexpr int vehicleHeight = 8;
constexpr int movingBarrageRows = 32;
constexpr int movingBarrageColumns = 16;
constexpr int outerRoll = 5;

void traceMovingBarrage(Dice dice, bool & offMap, const Map & map, Position & end, int range, int & direction)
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

    if (((dice.roll("launch_special:5") % 3) != 0) || weapon::inMovingBarrage(map, end))
    {
        dice.roll("launch_special:6");
        dice.roll("launch_special:7");
        int d = binary::masked(dice.roll("launch_special:8"), board::directionMask);

        for (int n = map.width + map.height; (n != 0) && weapon::inMovingBarrage(map, end); n--)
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
        end.x = 0, offMap = true;
    }

    if (end.x >= map.width)
    {
        end.x = map.width - 1, offMap = true;
    }

    if (end.y < -1)
    {
        end.y = -1, offMap = true;
    }
}

/* Use the blast column's parity even after the moving unit crosses into a different
   column. */
void displace(Battlefield & battlefield, Dice dice, const MovingBarrage & pulse, int index, int distance, int reach)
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
    const Position position = pulse.centre;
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
    Flight & flight = push.flight;
    push.from = start;
    flight.x = start.x * board::tilePixels;
    flight.y = screenY(map, start);
    flight.dx = (unit.position.x * board::tilePixels) + static_cast<int>(fixed) - flight.x;
    flight.dy = screenY(map, unit.position) + static_cast<int>(fixed) - flight.y;
    flight.travelStep = Flight::dropStep;
    flight.steps = flight.wholeSteps();
    flight.endHeight = 0;
    flight.height = unit.isSquad() ? 0 : vehicleHeight;
    push.hit = dice.roll("impact_event:4");
    push.impactRoll = dice.roll("impact_event:5");
    push.heading = board::heading(unitFrame(unit));

    if (!unit.isTitan())
    {
        push.heading = binary::masked((push.heading + ((binary::parity(dice.roll("impact_event:6")) != 0) ? 1 : -1)),
                                      board::directionMask);
    }

    flight.angle = unit.isSquad() ? board::heading(unitFrame(unit)) : push.heading;
}

void throwWreck(Loss & wreck, const Unit & unit, const Push & push)
{
    const Pixel end = projectilePosition(push.flight, push.flight.steps).point;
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
            const int before = battle.lossCount;
            combat::impactLoss(game, unit, crushed ? "land_push:1" : "land_push:2");

            if (!unit.isSquad() && (battle.lossCount > before))
            {
                throwWreck(game.battlefield.battle->losses.at(before), unit, push);
            }

            return;
        }
    }
}

} // namespace

/* Roll distance first, then scatter. The Pulsa shift by four always clears the scatter
   length, but all three draws still occur. */
bool weapon::launchPulsaRokkit(BattleGame & game, Unit & unit, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Map & map = battlefield.map;
    const Position from = unit.position;
    Position end = shot.cell;
    const int range = staggeredDistance(from, end);

    if (range < minimumRange)
    {
        unit.shotsRemaining = binary::masked((unit.shotsRemaining + weapon_bank::cost(2)), weapon_bank::all);
        return false;
    }

    bool & offMap = shot.data.emplace<PulsaShot>().offMap;
    int direction = tileDirection(from.x, from.y, end.x, end.y, 0);
    traceMovingBarrage(Dice{game.rng}, offMap, map, end, range, direction);

    if (end.y > map.height - weapon::bottomMargin)
    {
        end.y = map.height - weapon::bottomMargin, offMap = true;
    }

    shot.cell = end;
    Flight & flight = shot.flight;
    flight.angle = tileDirection(from.x, from.y, end.x, end.y, direction);
    flight.x = from.x * board::tilePixels;
    flight.y = screenY(map, from);
    flight.dx = (end.x * board::tilePixels) - flight.x;

    if (flight.dx == 0)
    {
        flight.dx++;
    }

    flight.dy = screenY(map, end) - flight.y;
    flight.height = weapon::launchHeight;
    flight.endHeight = board::elevationStep;
    flight.travelStep = Flight::movingBarrageStep;
    flight.delay = weapon::delayMs;

    const Pixel muzzle{.x = flight.x, .y = flight.y};
    Pixel to{.x = flight.x + flight.dx, .y = flight.y + flight.dy};
    const int span = combat::longestSide(muzzle, to);

    if (offMap)
    {
        to = combat::extendRay(map, muzzle, to);
    }

    weapon::fly(battle, shot, flight.angle, to.x, to.y, span);
    battle.activity.followToTile(battle.timing.missiles.at(flight.sheet).flight.at(flight.angle).ms.front() *
                                 ((span / Flight::movingBarrageStep) + 1) / 2);
    battle.areaFocus = shot.cell;
    return true;
}

void weapon::landPulsaRokkit(BattleGame & game, const Projectile & shot)
{
    Battle * battle = game.battlefield.battle.get();
    battle->activity.pause(weapon::startDelayMs);

    if (std::get<PulsaShot>(shot.data).offMap || (battle->movingBarrageCount == movingBarrageRows * movingBarrageColumns))
    {
        return;
    }

    const int d = shot.flight.angle;
    MovingBarrage & pulse = battle->movingBarrages.at(battle->movingBarrageCount++);
    pulse = MovingBarrage{
        .weapon = shot.weapon,
        .centre = shot.cell,
        .owner = game.battlefield.currentPlayer,
        .state = Dice{game.rng}.roll("pulsa_launch:1") % board::dieSides,
        .radius = 1,
        .direction = d,
        .action = (binary::masked(d, 3U) == 0) ? 3 : 1 + static_cast<int>(d >= 4),
    };
    pulse.snapshot.terrain.fill(board::fieldTerrain);
    pulse.snapshot.height.fill(board::fieldTerrain);
}

void markMovingBarrageNeighbours(Map & map, Position centre)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        weapon::markMovingBarrage(map, ringCell(centre, binary::parity(centre.x), d));
    }
}

void weapon::detonatePulsa(BattleGame & game, MovingBarrage & pulse)
{
    Battlefield & battlefield = game.battlefield;
    const int reach = pulse.radius + static_cast<int>(pulse.state == 5);
    const Position position = pulse.centre;
    weapon::snapshot(battlefield.map, pulse.centre, pulse.snapshot, true);
    weapon::snapshot(battlefield.map, pulse.centre, pulse.snapshot, false);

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
        weapon::markMovingBarrage(battlefield.map, position);
    }

    pulse.marked = true;

    if (reach == 2)
    {
        markMovingBarrageNeighbours(battlefield.map, position);
    }

    pulse.stage = MovingBarrageStage::Expanding;

    const int movingAction = pulse.state == finalState ? finalState : 0;
    pulse.action = pulse.state == 0 ? 4 : movingAction;
    pulse.frame = pulse.delay = 0;
}

void pulseDamage(BattleGame & game, const MovingBarrage & pulse)
{
    combat::damageGround(game, pulse.centre, binary::signExtend(pulse.weapon->penetration), pulse.radius);
}

bool weapon::finishExpandingPulsa(BattleGame & game, MovingBarrage & pulse)
{
    pulseDamage(game, pulse);

    if ((pulse.state == 0) || (pulse.state == finalState))
    {
        weapon::snapshot(game.battlefield.map, pulse.centre, pulse.snapshot, false);
        return false;
    }

    pulse.radius = 2;
    pulse.state = Dice{game.rng}.roll("impact_event:1") % finalState;
    pulse.stage = MovingBarrageStage::Settling;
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
        positionSquadMembers(game, unit);

        if (!final && (binary::parity(push.impactRoll) == 0))
        {
            rolls = 0;
        }
        else if (!outer && (!final || (unit.unitType->unitClass() == UnitClass::Infantry)))
        {
            combat::thinSquad(game, unit);
            combat::applyLoss(game, unit, "land_push:3");
            return;
        }
    }

    resolvePush(game, unit, push, rolls, final && !outer && !titan);
}
