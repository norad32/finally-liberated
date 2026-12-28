#include "battle/board/travel_cost.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/combat/losses.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/buildings.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr int hitSpacingMs = 200;

void misfire(BattleGame & game, Unit & gun, const Weapon & weapon)
{
    if (gun.isTitan())
    {
        return;
    }

    // The armour rolls count, but never save the gun.
    static_cast<void>(combat::impact(game, &gun, gun, weapon));
    combat::applyLoss(game, gun, "special_attack:1");
}

void kickBack(Battlefield & battlefield, Unit & gun, int facing)
{
    const int back = board::opposite(facing);
    const Position destination = board::adjacent(gun.position, back);

    if ((mapTile(battlefield.map, destination.x, destination.y) != nullptr) &&
        canLand(battlefield, gun, destination.x, destination.y, back))
    {
        refreshBuildings(battlefield, gun.position, destination);
        gun.position = gun.route.goal = destination;
        gun.reserved = gun.stripped = false;
    }
}

} // namespace

/* Kustom Kannons roll once for the volley. Each round aims at the marker again, but only a
   successful accuracy roll replaces the previous impact result. Each penetration gets its
   own callback. */
void weapon::fireKustom(BattleGame & game, Unit & attacker, Unit & target, const Weapon & weapon)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const int count = 1 + (Dice{game.random}.roll("special_attack:1") % 10);

    if (count == 1)
    {
        misfire(game, attacker, weapon);
        return;
    }

    const int facing = board::facing(attacker.position.facing);
    const Pixel muzzle = weapon::muzzle(battlefield.map, attacker, 0, facing);
    const Pixel origin = combat::tilePoint(battlefield.map, attacker.position);
    combat::ImpactResult result = combat::ImpactResult::None;

    for (int i = 0; i < count; i++)
    {
        Pixel aim = combat::tilePoint(battlefield.map, target.position);

        if (Dice{game.random}.roll("special_attack:9") % board::percent <= hitChance(battlefield, attacker, target, 0))
        {
            const combat::Impact impact = combat::impact(game, &attacker, target, weapon, aim);
            result = impact.result;
            aim = impact.nextAim();
        }

        if (result == combat::ImpactResult::None)
        {
            aim = combat::extendRay(battlefield.map, origin, aim);
        }

        Projectile & shot = battle.shots.at(battle.shotCount++);
        shot = Projectile{
            .weapon = &weapon,
            .source = battlefield.unitIndex(attacker),
            .target = battlefield.unitIndex(target),
            .tile = target.position,
            .flight =
                {
                    .x = muzzle.x,
                    .y = muzzle.y,
                    .delay = (result != combat::ImpactResult::None) ? hitSpacingMs * i : 1,
                    .height = weapon::weaponSlotHeight(attacker, 0),
                },
        };
        shot.land(result);
        weapon::fly(*battlefield.battle, shot, facing, aim.x, aim.y, combat::longestSide(muzzle, aim));
    }

    // The shots start above the old tile even after a freestanding gun kicks back.
    if (!attacker.isTitan())
    {
        kickBack(battlefield, attacker, facing);
    }
}
