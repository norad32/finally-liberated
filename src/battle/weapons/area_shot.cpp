#include "battle/combat/area_damage.hpp"
#include "battle/combat/force_field.hpp"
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
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"

namespace
{

/* Consume the direction even for a zero-length scatter. */
void scatterAim(const Map & map, Dice dice, Position & cell)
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
        cell = board::adjacent(cell, direction);
    }

    cell = combat::clampToMap(map, cell);
}

Pixel aimAreaShot(BattleGame & game, const Unit & attacker, const Unit * target, int slot, Projectile & shot)
{
    const Battlefield & battlefield = game.battlefield;
    shot.area = weapon::shotCount(attacker, slot) * shot.weapon->multiplier;

    if (!hasLineOfSight(battlefield.map,
                        attacker.position.x,
                        attacker.position.y,
                        sightHeight(attacker),
                        shot.cell.x,
                        shot.cell.y,
                        (target != nullptr) ? sightHeight(*target) : 0))
    {
        scatterAim(game.battlefield.map, Dice{game.rng}, shot.cell);
    }

    shot.redirected = battlefield.battle->forceFields && !attacker.isTitan() &&
                      combat::coveredByForceField(battlefield.map, shot.cell) &&
                      ((Dice{game.rng}.roll("intercept_cell:1") % 3) != 0);
    return combat::tilePoint(battlefield.map, shot.cell);
}

} // namespace

void weapon::fireAreaShot(BattleGame & game, const Unit & unit, const Unit * target, int slot, Projectile & shot)
{
    weapon::project(game.battlefield, unit, slot, shot, aimAreaShot(game, unit, target, slot, shot));
}

void weapon::landAreaShot(BattleGame & game, const Projectile & shot)
{
    // A deflected shell without another target flies off the map.
    if (shot.area != 0)
    {
        combat::areaHit(game, shot);
    }
}
