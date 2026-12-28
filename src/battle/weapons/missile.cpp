#include "battle/weapons/missile.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/volley.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int vortexDelayMs = 80;

} // namespace

void weapon::launchMissile(BattleGame & game, const Unit & unit, Projectile & shot)
{
    auto & battlefield = game.battlefield;
    auto & battle = *battlefield.battle;
    const bool vortex = shot.weapon->effect() == WeaponEffect::VortexMissile;
    const auto from = unit.position;

    const auto end = shot.tile;
    const int angle = tileDirection(from.x, from.y, end.x, end.y, 0);
    const int weaponSlotIndex = (vortex || unit.isTitan()) ? 2 : 0;
    const Pixel muzzle = weapon::muzzle(battlefield.map, unit, weaponSlotIndex, angle);
    Flight & flight = shot.flight;
    flight.height = weapon::weaponSlotHeight(unit, weaponSlotIndex);
    flight.endHeight = vortex ? board::elevationStep : flight.height + combat::missileRise;
    flight.x = muzzle.x;
    flight.y = muzzle.y;
    flight.delay = vortex ? vortexDelayMs : 1;
    Pixel aim = combat::tilePoint(battlefield.map, end);
    aim.x += static_cast<int>(vortex && (from.x == end.x));
    const int span = combat::longestSide(muzzle, aim);

    if (vortex && std::get<VortexShot>(shot.data).offMap)
    {
        aim = combat::extendRay(battlefield.map, muzzle, aim);
    }

    const BattleActivityState before = battle.activity;
    weapon::fly(*battlefield.battle, shot, angle, aim.x, aim.y, span);
    battle.areaFocus = end;
    battle.activity.followToTile();

    if (vortex && (span <= combat::shortSpan))
    {
        battle.activity.resume(before);
    }
}

int weapon::rollPayload(Dice dice)
{
    return 3 + (dice.roll("launch_special:2") % 4);
}
