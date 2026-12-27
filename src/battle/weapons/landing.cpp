#include "battle/weapons/landing.hpp"
#include "battle/combat/area_damage.hpp"
#include "battle/weapons/pulsa_rokkit.hpp"
#include "battle/weapons/vortex_missile.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"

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
