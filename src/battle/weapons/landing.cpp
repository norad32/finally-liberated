#include "battle/weapons/landing.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/io/catalog.hpp"

bool combat::resolveProjectile(BattleGame & game, Projectile & shot)
{
    switch (shot.weapon->effect())
    {
        case WeaponEffect::BarrageMissile:
            return weapon::landBarrage(game, shot);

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

        case WeaponEffect::AreaShot:
            weapon::landAreaShot(game, shot);
            break;

        case WeaponEffect::DestroyerRockets:
            weapon::landDestroyerRocket(game, shot);
            break;

        case WeaponEffect::WeirdboyTower:
            weapon::landTowerShot(game, shot);
            break;

        case WeaponEffect::LiftaDroppa:
            // Only the last beam has an effect, and dropVictim() has already handled it.
            break;

        case WeaponEffect::KustomKannon:
        case WeaponEffect::BubbleChukka:
        case WeaponEffect::Snapper:
        case WeaponEffect::Shot:
            weapon::landShot(game, shot);
            break;
    }

    return false;
}
