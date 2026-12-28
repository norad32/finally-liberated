#include "battle/weapons/launch.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"

namespace
{

constexpr int shotSpacingMs = 100;

Projectile &
addShot(Battlefield & battlefield, const Unit & unit, const Unit * target, const Weapon & weapon, const Position * tile)
{
    Battle & battle = *battlefield.battle;
    Projectile & shot = battle.shots.at(battle.shotCount++);
    shot = Projectile{
        .weapon = &weapon,
        .source = battlefield.unitIndex(unit),
        .target = (target != nullptr) ? battlefield.unitIndex(*target) : -1,
        .tile = (tile != nullptr) ? *tile : target->position,
        .flight = {.delay = (battle.shotCount - battle.volleyStart) * shotSpacingMs},
    };
    return shot;
}

} // namespace

/* A ground volley has no unit target. Each weapon slot inherits the preceding
   weapon slot's scattered tile, but the bank tests range against the original. */
void weapon::launch(BattleGame & game, Unit & attacker, Unit * target, int weaponSlotIndex, int previous, Position * tile)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Weapon * weapon = unitWeapon(attacker, weaponSlotIndex);

    switch (weapon->effect())
    {
        case WeaponEffect::LiftaDroppa:
            weapon::fireLifta(game, attacker, *target, *weapon, previous);
            return;

        case WeaponEffect::KustomKannon:
            weapon::fireKustom(game, attacker, *target, *weapon);
            return;

        case WeaponEffect::WeirdboyTower:
            weapon::fireTower(game, attacker, *target, *weapon);
            return;

        case WeaponEffect::BubbleChukka:
            weapon::fireChukka(game, attacker, *target, weaponSlotIndex, addShot(battlefield, attacker, target, *weapon, tile));
            return;

        case WeaponEffect::Flame:
            weapon::fireFlame(game, attacker, addShot(battlefield, attacker, target, *weapon, tile));
            return;

        case WeaponEffect::BarrageMissile:
            weapon::launchBarrageMissile(game, attacker, addShot(battlefield, attacker, target, *weapon, tile));
            return;

        case WeaponEffect::WarpMissile:
            weapon::launchWarp(game, attacker, addShot(battlefield, attacker, target, *weapon, tile));
            return;

        case WeaponEffect::VortexMissile:
            weapon::launchVortex(game, attacker, addShot(battlefield, attacker, target, *weapon, tile));
            return;

        case WeaponEffect::PulsaRokkit:
        {
            Projectile & shot = addShot(battlefield, attacker, target, *weapon, tile);

            if (!weapon::launchPulsaRokkit(game, attacker, shot))
            {
                battle.shotCount--;
                return;
            }

            if (tile != nullptr)
            {
                *tile = shot.tile;
            }

            return;
        }

        case WeaponEffect::Barrage:
        {
            Projectile & shot = addShot(battlefield, attacker, target, *weapon, tile);
            weapon::fireBarrage(game, attacker, target, weaponSlotIndex, shot);

            if (tile != nullptr)
            {
                battle.activity.followToTile();
                *tile = shot.tile;
            }

            return;
        }

        case WeaponEffect::DestruktorRokkits:
            if (!weapon::launchDestruktorRokkit(game, attacker, addShot(battlefield, attacker, target, *weapon, tile)))
            {
                battle.shotCount--;
            }

            return;

        // These should have effects of their own. Until then, they fire ordinary shots.
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            weapon::fireShot(game, attacker, *target, weaponSlotIndex, addShot(battlefield, attacker, target, *weapon, tile));
            return;
    }
}
