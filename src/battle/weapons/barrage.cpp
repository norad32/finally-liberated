#include "battle/combat/area_damage.hpp"
#include "battle/combat/deflector_shield.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"

namespace
{

/* Consume the direction even for a zero-length scatter. */
void scatterAim(const Map & map, Dice dice, Position & tile)
{
    if ((dice.roll("scatter_aim:1") % 3) == 0)
    {
        return;
    }

    const int first = dice.roll("scatter_aim:2");
    int steps = binary::masked(first + 1, static_cast<unsigned>(dice.roll("scatter_aim:3") + 3) & 3U);
    const int direction = binary::masked(dice.roll("scatter_aim:4"), board::directionMask);

    while ((steps--) != 0)
    {
        tile = board::adjacent(tile, direction);
    }

    tile = combat::clampToMap(map, tile);
}

Pixel aimBarrage(BattleGame & game, const Unit & attacker, const Unit * target, int weaponSlotIndex, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    shot.area = weapon::shotCount(attacker, weaponSlotIndex) * shot.weapon->rateOfFire;

    if (!hasLineOfSight(battlefield.map,
                        attacker.position.x,
                        attacker.position.y,
                        sightHeight(attacker),
                        shot.tile.x,
                        shot.tile.y,
                        (target != nullptr) ? sightHeight(*target) : 0))
    {
        scatterAim(game.battlefield.map, Dice{game.random}, shot.tile);
    }

    shot.redirected = battlefield.battle->deflectorShields && !attacker.isTitan() &&
                      combat::coveredByDeflectorShield(battlefield.map, shot.tile) &&
                      ((Dice{game.random}.roll("intercept_cell:1") % 3) != 0);
    return combat::tilePoint(battlefield.map, shot.tile);
}

} // namespace

void weapon::fireBarrage(BattleGame & game, const Unit & unit, const Unit * target, int weaponSlotIndex, Projectile & shot)
{
    weapon::project(game.battlefield, unit, weaponSlotIndex, shot, aimBarrage(game, unit, target, weaponSlotIndex, shot));
}

void weapon::landBarrage(BattleGame & game, const Projectile & shot)
{
    if (shot.area != 0)
    {
        combat::areaHit(game, shot);
    }
}
