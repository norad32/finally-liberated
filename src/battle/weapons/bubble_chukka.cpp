#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"

void weapon::fireChukka(BattleGame & game, const Unit & attacker, Unit & target, int weaponSlotIndex, Projectile & shot)
{
    constexpr int forceBubbles = 2;
    constexpr int odds = 4;

    for (int i = 0; i < forceBubbles; i++)
    {
        if ((Dice{game.random}.roll("raw_attack_target:1") % odds) == 0)
        {
            target.flags |= unit_flag::inForceBubble;
        }
    }

    weapon::project(game.battlefield, attacker, weaponSlotIndex, shot, weapon::aimAtUnit(game.battlefield, target, shot.tile));
}
