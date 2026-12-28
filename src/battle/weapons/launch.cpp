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
addShot(Battlefield & battlefield, const Unit & unit, const Unit * target, const Weapon & weapon, const Position * cell)
{
    Battle & battle = *battlefield.battle;
    Projectile & shot = battle.shots.at(battle.shotCount++);
    shot = Projectile{
        .weapon = &weapon,
        .source = battlefield.unitIndex(unit),
        .target = (target != nullptr) ? battlefield.unitIndex(*target) : -1,
        .cell = (cell != nullptr) ? *cell : target->position,
        .flight = {.delay = (battle.shotCount - battle.volleyStart) * shotSpacingMs},
    };
    return shot;
}

} // namespace

/* A ground salvo has no unit target. Each weapon slot inherits the preceding
   weapon slot's scattered cell, but the bank tests range against the original. */
void weapon::launch(BattleGame & game, Unit & attacker, Unit * target, int slot, int previous, Position * cell)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;
    const Weapon * weapon = unitWeapon(attacker, slot);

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
            weapon::fireChukka(game, attacker, *target, slot, addShot(battlefield, attacker, target, *weapon, cell));
            return;

        case WeaponEffect::Flame:
            weapon::fireFlame(game, attacker, addShot(battlefield, attacker, target, *weapon, cell));
            return;

        case WeaponEffect::BarrageMissile:
            weapon::launchBarrageMissile(game, attacker, addShot(battlefield, attacker, target, *weapon, cell));
            return;

        case WeaponEffect::WarpMissile:
            weapon::launchWarp(game, attacker, addShot(battlefield, attacker, target, *weapon, cell));
            return;

        case WeaponEffect::VortexMissile:
            weapon::launchVortex(game, attacker, addShot(battlefield, attacker, target, *weapon, cell));
            return;

        case WeaponEffect::PulsaRokkit:
        {
            Projectile & shot = addShot(battlefield, attacker, target, *weapon, cell);

            if (!weapon::launchPulsaRokkit(game, attacker, shot))
            {
                battle.shotCount--;
                return;
            }

            if (cell != nullptr)
            {
                *cell = shot.cell;
            }

            return;
        }

        case WeaponEffect::Barrage:
        {
            Projectile & shot = addShot(battlefield, attacker, target, *weapon, cell);
            weapon::fireBarrage(game, attacker, target, slot, shot);

            if (cell != nullptr)
            {
                battle.activity.followToTile();
                *cell = shot.cell;
            }

            return;
        }

        case WeaponEffect::DestruktorRokkits:
            if (!weapon::launchDestruktorRokkit(game, attacker, addShot(battlefield, attacker, target, *weapon, cell)))
            {
                battle.shotCount--;
            }

            return;

        // These should have effects of their own. Until then, they fire ordinary shots.
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            weapon::fireShot(game, attacker, *target, slot, addShot(battlefield, attacker, target, *weapon, cell));
            return;
    }
}
