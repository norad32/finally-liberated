#include "battle/weapons/volley.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"

// The bubble traps the next shots that its target fires, so that they hit the target itself.
void weapon::fireChukka(BattleGame & game, const Unit & attacker, Unit & target, int slot, Projectile & shot)
{
    constexpr int bubbles = 2;
    constexpr int odds = 4;

    for (int i = 0; i < bubbles; i++)
    {
        if ((Dice{game.rng}.roll("raw_attack_target:1") % odds) == 0)
        {
            target.flags |= unit_flag::inBubble;
        }
    }

    weapon::project(game.battlefield, attacker, slot, shot, weapon::aimAtUnit(game.battlefield, target, shot.cell));
}
