#include "battle/board/travel_cost.hpp"
#include "battle/combat/casualties.hpp"
#include "battle/combat/damage.hpp"
#include "battle/combat/flight.hpp"
#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/structures.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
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
    combat::casualty(game, gun, "special_attack:1");
}

void kickBack(Battlefield & battlefield, Unit & gun, int facing)
{
    const int back = board::opposite(facing);
    const Position dest = board::adjacent(gun.position, back);

    if ((mapCell(battlefield.map, dest.x, dest.y) != nullptr) && canLand(battlefield, gun, dest.x, dest.y, back))
    {
        refreshStructures(battlefield, gun.position, dest);
        gun.position = gun.route.goal = dest;
        gun.reserved = gun.stripped = false;
    }
}

} // namespace

/* Kustom guns roll once for the volley. Each round aims at the marker again, but only a
   successful accuracy roll replaces the previous impact result. Each penetration gets its
   own callback. */
void weapon::fireKustom(BattleGame & game, Unit & attacker, Unit & target, const Weapon & weapon)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const int count = 1 + (Dice{game.rng}.roll("special_attack:1") % 10);

    if (count == 1)
    {
        misfire(game, attacker, weapon);
        return;
    }

    const int facing = board::heading(attacker.position.facing);
    const Pixel offset = weapon::mountOffset(attacker, 0, facing);
    const Pixel origin = combat::tilePoint(battlefield.map, attacker.position);
    combat::ImpactResult result = combat::ImpactResult::None;

    for (int i = 0; i < count; i++)
    {
        Pixel aim = combat::tilePoint(battlefield.map, target.position);

        if (Dice{game.rng}.roll("special_attack:9") % board::percent <= hitChance(battlefield, attacker, target, 0))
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
            .cell = target.position,
            .flight =
                {
                    .x = origin.x + offset.x,
                    .y = origin.y + offset.y,
                    .delay = (result != combat::ImpactResult::None) ? hitSpacingMs * i : 1,
                    .height = attacker.unitType->offsets.front().at(2),
                },
        };
        shot.land(result);
        weapon::fly(*battlefield.battle,
                    shot,
                    facing,
                    aim.x,
                    aim.y,
                    combat::longestSide({.x = shot.flight.x, .y = shot.flight.y}, aim));
    }

    // The shots start above the old cell even after a freestanding gun kicks back.
    if (!attacker.isTitan())
    {
        kickBack(battlefield, attacker, facing);
    }
}
