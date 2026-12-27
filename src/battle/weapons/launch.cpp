#include "battle/weapons/launch.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/combat/impact.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/weapons/vortex_missile.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/fields.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"

namespace
{

constexpr int shotSpacingMs = 100;

Projectile & addShot(MatchState & session, const Unit & unit, const Unit * target, const Weapon * weapon, const Position * cell)
{
    Battle & battle = *session.battle;
    Projectile & shot = battle.shots.at(battle.shot_count++);
    shot = Projectile{
        .weapon = weapon,
        .source = session.unitIndex(&unit),
        .target = (target != nullptr) ? session.unitIndex(target) : -1,
        .cell = (cell != nullptr) ? *cell : target->position,
        .delay = (battle.shot_count - battle.volley_start) * shotSpacingMs,
    };
    return shot;
}

} // namespace

/* A ground salvo has no unit target. Each mount inherits the preceding
   mount's scattered cell, but the bank tests range against the original. */
void combat_effects::launch(BattleGame * game, Unit * left, Unit * t, int slot, int previous, Position * cell)
{
    MatchState & session = game->session;
    Battle & battle = *session.battle;
    const Weapon * weapon = unitWeapon(left, slot);

    switch (weapon->effect())
    {
        case WeaponEffect::LiftaDroppa:
            weapon_effects::fireLifta(*game, left, t, weapon, previous);
            return;

        case WeaponEffect::KustomKannon:
            weapon_effects::fireKustom(*game, left, t, weapon);
            return;

        case WeaponEffect::BarrageMissile:
            weapon_effects::launchBarrage(*game, *left, addShot(session, *left, t, weapon, cell));
            return;

        case WeaponEffect::WarpMissile:
            weapon_effects::launchWarp(*game, *left, addShot(session, *left, t, weapon, cell));
            return;

        case WeaponEffect::VortexMissile:
            weapon_effects::launchVortex(*game, *left, addShot(session, *left, t, weapon, cell));
            return;

        case WeaponEffect::PulsaRokkit:
        {
            Projectile & shot = addShot(session, *left, t, weapon, cell);

            if (!weapon_effects::launchPulsaRokkit(*game, *left, shot))
            {
                battle.shot_count--;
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
            Projectile & shot = addShot(session, *left, t, weapon, cell);
            weapon_effects::fireAreaShot(*game, *left, t, slot, shot);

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
            weapon_effects::fireShot(*game, *left, *t, slot, addShot(session, *left, t, weapon, cell));
            return;
    }
}

bool combat::resolveProjectile(BattleGame & game, Projectile & shot)
{
    switch (shot.missile)
    {
        case Missile::Barrage:
            return weapon_effects::landBarrage(game, shot);

        case Missile::Warp:
            weapon_effects::landWarp(game, shot);
            return false;

        case Missile::Vortex:
            combat_effects::startVortex(game, shot);
            return false;

        case Missile::None:
            break;
    }

    if (shot.pulsa)
    {
        startPulse(&game, &shot);
    }
    else if (shot.area != 0)
    {
        combat::areaHit(game, &shot);
    }
    else
    {
        weapon_effects::landShot(game, shot);
    }

    return false;
}
