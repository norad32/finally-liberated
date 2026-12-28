#include "battle/combat/separation.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/gunnery.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::retreating;

struct Reaction
{
    Unit * unit{};
    int value{};
    int bank{4};
};

void rateSnapFireBanks(BattleGame & game, const Unit & target, Unit & attacker, Reaction & best)
{
    // Every bank inherits the distance that anti-air mounts have halved.
    int range = combat::separation(attacker, target);

    for (int bank = 0; bank < 4; bank++)
    {
        if ((bank == 2) || (weapon_bank::value(attacker.snapFireShots, bank) == 0))
        {
            continue;
        }

        const WeaponProfile profile = weaponProfile(attacker, bank);
        int value = 0;

        for (int i = profile.first; i < profile.end; i++)
        {
            const Weapon * weapon = unitWeapon(attacker, i);

            if ((weapon == nullptr) || ((weapon->effect() == WeaponEffect::AreaShot) && (target.altitude > 1)) ||
                (weapon->isSpecial() && (target.altitude != 0)))
            {
                continue;
            }

            if (gunnery::mountReaches(*weapon, target, &range))
            {
                value += targetValue(game.battlefield, Dice{game.rng}, attacker, target, i);
            }
        }

        if ((value > best.value) || ((value == best.value) && (profile.bank > best.bank)))
        {
            best = {.unit = &attacker, .value = value, .bank = profile.bank};
        }
    }
}

} // namespace

bool snapFire(BattleGame & game, Unit & target)
{
    if (((target.flags & outOfAction) != 0U) || ((target.flags & unit_flag::acted) == 0U))
    {
        return false;
    }

    target.flags &= ~unit_flag::acted;
    Battlefield & battlefield = game.battlefield;
    Reaction best;

    for (Unit & attacker : battlefield.allUnits())
    {
        if (!hostile(battlefield, attacker.side, target.side) || (attacker.snapFireShots == 0) || !attacker.isActive())
        {
            continue;
        }

        if (!hasLineOfSight(battlefield.map, target, attacker))
        {
            continue;
        }

        rateSnapFireBanks(game, target, attacker, best);
    }

    const bool moving = battlefield.battle->phase.is(Phase::Moving);

    if ((best.unit == nullptr) || !fireBank(game, *best.unit, target, best.bank, true))
    {
        return false;
    }

    /* A reaction interrupts movement before the usual route-completion
       callback. The player can no longer roll the move back. */
    if (battlefield.turn == battlefield.viewer)
    {
        cancelUndo(battlefield);

        if (moving)
        {
            battlefield.battle->markerTime = marker_state::markerAbsent;
        }
    }

    return true;
}
