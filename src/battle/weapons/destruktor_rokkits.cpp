#include "battle/combat/area_damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/deflector_shield.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int strengths = 5;
constexpr int areaPerStrength = 2;
constexpr int rocketDelayMs = 10;

bool isDeflected(BattleGame & game, const Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    return battlefield.battle->deflectorShields && combat::coveredByDeflectorShield(battlefield.map, shot.tile) &&
           ((Dice{game.random}.roll("launch_special:4") % 3) != 0);
}

} // namespace

bool weapon::launchDestruktorRokkit(BattleGame & game, const Unit & unit, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const int strength = Dice{game.random}.roll("launch_special:3") % strengths;

    if (strength == 0)
    {
        return false;
    }

    const Pixel muzzle = weapon::muzzle(battlefield.map, unit, 0, board::facing(unit.position.facing));
    const Pixel aim = combat::tilePoint(battlefield.map, shot.tile);
    const int angle = tileDirection(unit.position.x, unit.position.y, shot.tile.x, shot.tile.y, 0);
    const int span = combat::longestSide(muzzle, aim);
    shot.area = strength * areaPerStrength;
    Flight & flight = shot.flight;
    flight.x = muzzle.x;
    flight.y = muzzle.y;
    flight.height = weapon::weaponSlotHeight(unit, 0);
    flight.endHeight = board::elevationStep;
    flight.delay = rocketDelayMs;

    const BattleActivityState before = battle.activity;
    weapon::fly(battle, shot, angle, aim.x, aim.y, span);
    battle.areaFocus = shot.tile;
    battle.activity.followToTile();

    if (span <= combat::shortSpan)
    {
        battle.activity.resume(before);
    }

    if (isDeflected(game, shot))
    {
        shot.area = 0;
        shot.land(combat::ImpactResult::Deflected);
        shot.redirected = true;
    }

    return true;
}

void weapon::landDestruktorRokkit(BattleGame & game, const Projectile & shot)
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
