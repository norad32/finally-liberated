#include "battle/combat/area_damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/force_field.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int strengths = 5;
constexpr int areaPerStrength = 2;
constexpr int rocketDelayMs = 10;

bool isDeflected(BattleGame & game, const Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    return battlefield.battle->forceFields && combat::coveredByForceField(battlefield.map, shot.cell) &&
           ((Dice{game.rng}.roll("launch_special:4") % 3) != 0);
}

} // namespace

bool weapon::launchDestroyerRocket(BattleGame & game, const Unit & unit, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const int strength = Dice{game.rng}.roll("launch_special:3") % strengths;

    if (strength == 0)
    {
        return false;
    }

    const Pixel offset = weapon::mountOffset(unit, 0, board::heading(unit.position.facing));
    const Pixel origin = combat::tilePoint(battlefield.map, unit.position);
    const Pixel muzzle{.x = origin.x + offset.x, .y = origin.y + offset.y};
    const Pixel aim = combat::tilePoint(battlefield.map, shot.cell);
    const int angle = tileDirection(unit.position.x, unit.position.y, shot.cell.x, shot.cell.y, 0);
    const int span = combat::longestSide(muzzle, aim);
    shot.area = strength * areaPerStrength;
    Flight & flight = shot.flight;
    flight.x = muzzle.x;
    flight.y = muzzle.y;
    flight.height = binary::signExtend(unit.unitType->offsets.front().at(2));
    flight.endHeight = board::elevationStep;
    flight.delay = rocketDelayMs;

    const BattlePhase before = battle.phase;
    weapon::fly(battle, shot, angle, aim.x, aim.y, span);
    battle.areaFocus = shot.cell;
    battle.phase.followToTile();

    if (span <= combat::shortSpan)
    {
        battle.phase.resume(before);
    }

    if (isDeflected(game, shot))
    {
        // The field takes the blast away. The rocket goes on like an ordinary shot.
        shot.area = 0;
        shot.land(combat::ImpactResult::Deflected);
        shot.redirected = true;
    }

    return true;
}

void weapon::landDestroyerRocket(BattleGame & game, const Projectile & shot)
{
    if (shot.area != 0)
    {
        combat::areaHit(game, shot);
    }
    else
    {
        weapon::landShot(game, shot);
    }
}
