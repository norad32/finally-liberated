#include "battle/combat/casualties.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/combat/tower_power.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <variant>
#include <vector>

namespace
{

constexpr int firstShotMs = 2000;
constexpr int shotSpacingMs = 200;
constexpr int overloadMs = 2600;

void addSpark(Battlefield & battlefield, Dice dice, const Unit & ally, const Unit & tower)
{
    constexpr int shortestWaitMs = 200;
    const Pixel start = combat::tilePoint(battlefield.map, ally.position);
    battlefield.battle->sparks.push_back(Spark{
        .tower = tower.position,
        .delay = shortestWaitMs + (dice.roll("special_parameters:2") % shortestWaitMs),
        .flight = {.x = start.x, .y = start.y, .endHeight = board::elevationStep},
    });
}

void startFlight(const Map & map, Dice dice, Spark & spark)
{
    constexpr int slowest = 15;
    constexpr int speeds = 10;
    constexpr int startMs = 10;
    constexpr int south = 4;
    const Pixel end = combat::tilePoint(map, board::adjacent(spark.tower, south));
    Flight & flight = spark.flight;
    flight.dx = end.x - flight.x;
    flight.dy = end.y - flight.y;
    flight.travelStep = slowest + (dice.roll("special_spark:1") % speeds);
    flight.steps = (std::max(abs(flight.dx), abs(flight.dy)) / flight.travelStep) + 1;
    spark.flying = true;
    spark.frame = Spark::hidden;
    spark.delay = startMs;
}

// Returns false once the spark has reached the tower.
bool advanceSpark(BattleGame & game, Spark & spark, int elapsed)
{
    const Battlefield & battlefield = game.battlefield;
    spark.delay -= elapsed;

    while (spark.delay <= 0)
    {
        const auto & times = battlefield.battle->timing.spark.at(static_cast<size_t>(spark.flying));
        spark.frame++;

        if (!spark.flying && (spark.frame >= times.count))
        {
            startFlight(battlefield.map, Dice{game.rng}, spark);
            return true;
        }

        if (spark.flying && ((++spark.flight.frame >= spark.flight.steps) || (times.count == 0)))
        {
            return false;
        }

        spark.delay += times.ms.at(spark.frame % times.count);
    }

    return true;
}

void startOverload(Battlefield & battlefield, const Unit & tower, const Weapon & weapon)
{
    Battle & battle = *battlefield.battle;
    const int heading = board::heading(tower.position.facing);
    battle.shots.at(battle.shotCount++) = Projectile{
        .weapon = &weapon,
        .source = battlefield.unitIndex(tower),
        .target = -1,
        .cell = tower.position,
        .flight =
            {
                .remaining = overloadMs + tower.timing->charge.at(heading).total(),
                .sheet = -1,
            },
        .data = TowerOverload{},
    };
    battle.phase.awaitImpact();
}

// Kills every squad nearby, on both sides, and then the tower itself.
void explode(BattleGame & game, Unit & tower)
{
    const int radius = 1 + (Dice{game.rng}.roll("overload_event:1") % 3);

    for (Unit & unit : game.battlefield.allUnits())
    {
        const int distance = combat::separation(unit, tower);

        if (unit.isActive() && unit.isSquad() && (distance > 0) && (distance < radius))
        {
            combat::removeAllMembers(game, unit, true);
        }
    }

    combat::impactLoss(game, tower, "overload_event:1");
}

} // namespace

void weapon::fireTower(BattleGame & game, const Unit & tower, Unit & target, const Weapon & weapon)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Dice dice{game.rng};
    const auto power =
        combat::towerPower(battlefield, dice, tower, [&](const Unit & ally) { addSpark(battlefield, dice, ally, tower); });

    if (!power)
    {
        startOverload(battlefield, tower, weapon);
        return;
    }

    Weapon charged = weapon;
    charged.penetration = static_cast<int8_t>(power->strength);
    const int chance = power->chance - coverValue(*mapCell(battlefield.map, target.position.x, target.position.y));
    const Pixel offset = weapon::mountOffset(tower, 0, board::heading(tower.position.facing));
    const Pixel origin = combat::tilePoint(battlefield.map, tower.position);
    const Pixel muzzle{.x = origin.x + offset.x, .y = origin.y + offset.y};
    const int angle = tileDirection(tower.position.x, tower.position.y, target.position.x, target.position.y, 0);
    // As in the original, no shot of a volley penetrates once a shield or armour has held.
    auto hit = combat::ImpactResult::Penetrated;

    for (int i = 0; i < power->shots; i++)
    {
        Pixel aim = combat::tilePoint(battlefield.map, target.position);
        auto result = combat::ImpactResult::None;

        if (dice.roll("special_attack:8") % board::percent <= chance)
        {
            const combat::Impact impact = combat::impact(game, &tower, target, charged, aim);

            if ((impact.result == combat::ImpactResult::Intercepted) || (impact.result == combat::ImpactResult::Stopped))
            {
                hit = impact.result;
            }

            result = impact.result == combat::ImpactResult::None ? impact.result : hit;
            aim = impact.nextAim();
        }

        if (result == combat::ImpactResult::None)
        {
            aim = combat::extendRay(battlefield.map, muzzle, aim);
        }

        aim.x += static_cast<int>(aim.x == muzzle.x);
        Projectile & shot = battle.shots.at(battle.shotCount++);
        shot = Projectile{
            .weapon = &weapon,
            .source = battlefield.unitIndex(tower),
            .target = battlefield.unitIndex(target),
            .cell = target.position,
            .flight =
                {
                    .x = muzzle.x,
                    .y = muzzle.y,
                    .delay = firstShotMs + (shotSpacingMs * i),
                    .height = binary::signExtend(tower.unitType->offsets.front().at(2)),
                    .endHeight = board::elevationStep,
                },
        };
        shot.land(result);
        weapon::fly(battle, shot, angle, aim.x, aim.y, combat::longestSide(muzzle, aim));
    }
}

void weapon::dischargeTower(BattleGame & game, const Projectile & shot)
{
    Unit & tower = game.battlefield.units.at(shot.source);

    if (!tower.isDestroyed())
    {
        combat::startRecoil(tower, game.battlefield.viewOf(tower), 0);
    }

    game.events(battle_event::TowerDischarged{.unitIndex = shot.source});
}

void weapon::landTowerShot(BattleGame & game, const Projectile & shot)
{
    game.battlefield.battle->impactForgotten = true;
    const bool overload = std::holds_alternative<TowerOverload>(shot.data);
    Unit & unit = game.battlefield.units.at(overload ? shot.source : shot.target);

    if (unit.isDestroyed())
    {
        return;
    }

    if (overload)
    {
        explode(game, unit);
    }
    else if (shot.result == combat::ImpactResult::Intercepted)
    {
        combat::shieldHit(game, unit, *shot.weapon, true);
    }
    else if ((shot.result == combat::ImpactResult::Penetrated) && !combat::absorbDamage(game, unit, 1))
    {
        combat::impactLoss(game, unit, "tower_event:1");
    }
}

void weapon::advanceSparks(BattleGame & game, int elapsed)
{
    std::vector<Spark> & sparks = game.battlefield.battle->sparks;

    // The newest spark comes first, as with shots.
    for (size_t i = sparks.size(); i > 0; i--)
    {
        if (!advanceSpark(game, sparks.at(i - 1), elapsed))
        {
            sparks.erase(sparks.begin() + static_cast<std::ptrdiff_t>(i - 1));
        }
    }
}
