#include "battle/combat/casualties.hpp"
#include "battle/combat/damage.hpp"
#include "battle/weapons/effects.hpp"
#include "battle/weapons/launch.hpp"
#include "battle/weapons/missile.hpp"
#include "fl/battle.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"

void weapon_effects::launchWarp(BattleGame & game, const Unit & unit, Projectile & shot)
{
    shot.missile = Missile::Warp;
    shot.payload = missile::rollPayload(Dice{game.rng}); // The severity of the last critical hit.
    missile::launch(game, unit, shot);
}

void weapon_effects::landWarp(BattleGame & game, const Projectile & shot)
{
    if (shot.target < 0)
    {
        return;
    }

    auto & unit = game.session.units.at(shot.target);

    if ((unit.flags & unit_flag::destroyed) != 0U)
    {
        return;
    }

    if ((unit.flags & unit_flag::titan) != 0U)
    {
        combat::absorbDamage(game, &unit, 0);
        combat::absorbDamage(game, &unit, 0);

        if (combat::absorbDamage(game, &unit, shot.payload))
        {
            game.events(battle_event::ArmourHit{.unitIndex = shot.target});
            return;
        }
    }

    combat::thinSquad(game, &unit);
    combat::impactLoss(game, &unit, "missile_flight:1");
}
