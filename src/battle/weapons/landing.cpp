#include "battle/weapons/landing.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/io/catalogue.hpp"

bool combat::resolveProjectile(BattleGame & game, Projectile & shot)
{
    switch (shot.weapon->effect())
    {
        case WeaponEffect::BarrageMissile:
            return weapon::landBarrageMissile(game, shot);

        case WeaponEffect::Flame:
            return weapon::landFlame(game, shot);

        case WeaponEffect::WarpMissile:
            weapon::landWarp(game, shot);
            break;

        case WeaponEffect::VortexMissile:
            weapon::landVortex(game, shot);
            break;

        case WeaponEffect::PulsaRokkit:
            weapon::landPulsaRokkit(game, shot);
            break;

        case WeaponEffect::Barrage:
            weapon::landBarrage(game, shot);
            break;

        case WeaponEffect::DestruktorRokkits:
            weapon::landDestruktorRokkit(game, shot);
            break;

        case WeaponEffect::WeirdboyTower:
            weapon::landTowerShot(game, shot);
            break;

        case WeaponEffect::LiftaDroppa:
        case WeaponEffect::BubbleChukka:
            // The Force Bubble takes effect at launch. The last beam has already dropped its victim.
            break;

        case WeaponEffect::KustomKannon:
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            weapon::landShot(game, shot);
            break;
    }

    return false;
}
