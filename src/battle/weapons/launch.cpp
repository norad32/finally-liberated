#include "battle/weapons/launch.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/impact.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/weapons/vortex_missile.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"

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
        .delay = (battle.shotCount - battle.volleyStart) * shotSpacingMs,
    };
    return shot;
}

} // namespace

/* A ground salvo has no unit target. Each mount inherits the preceding
   mount's scattered cell, but the bank tests range against the original. */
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

        case WeaponEffect::BarrageMissile:
            weapon::launchBarrage(game, attacker, addShot(battlefield, attacker, target, *weapon, cell));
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

        case WeaponEffect::AreaShot:
        {
            Projectile & shot = addShot(battlefield, attacker, target, *weapon, cell);
            weapon::fireAreaShot(game, attacker, target, slot, shot);

            if (cell != nullptr)
            {
                battle.phase.followToTile();
                *cell = shot.cell;
            }

            return;
        }

        // These should have effects of their own. Until then, they fire ordinary shots.
        case WeaponEffect::WeirdboyTower:
        case WeaponEffect::BubbleChukka:
        case WeaponEffect::Flame:
        case WeaponEffect::Snapper:
        case WeaponEffect::DestroyerRockets:
        case WeaponEffect::Shot:
            weapon::fireShot(game, attacker, *target, slot, addShot(battlefield, attacker, target, *weapon, cell));
            return;
    }
}

bool combat::resolveProjectile(BattleGame & game, Projectile & shot)
{
    switch (shot.missile)
    {
        case Missile::Barrage:
            return weapon::landBarrage(game, shot);

        case Missile::Warp:
            weapon::landWarp(game, shot);
            return false;

        case Missile::Vortex:
            weapon::startVortex(game, shot);
            return false;

        case Missile::None:
            break;
    }

    if (shot.pulsa)
    {
        startPulse(game, shot);
    }
    else if (shot.area != 0)
    {
        combat::areaHit(game, shot);
    }
    else
    {
        weapon::landShot(game, shot);
    }

    return false;
}
