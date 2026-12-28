#include "battle/combat/separation.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/firing.hpp"
#include "battle/weapons/gunnery.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"

namespace
{

constexpr unsigned outOfAction = unit_flag::inactive | unit_flag::routed;

struct Reaction
{
    Unit * unit{};
    int value{};
    int bank{4};
};

void rateSnapFireBanks(BattleGame & game, const Unit & target, Unit & attacker, Reaction & best)
{
    // Every bank inherits the distance that anti-air weapon slots have halved.
    int range = combat::separation(attacker, target);

    for (int bank = weapon_bank::primary; bank < weapon_bank::banks; bank++)
    {
        if ((bank == weapon_bank::oneShot) || (weapon_bank::value(attacker.snapFireShots, bank) == 0))
        {
            continue;
        }

        const WeaponBank profile = weaponBank(attacker, bank);
        int value = 0;

        for (int i = profile.first; i < profile.end; i++)
        {
            const Weapon * weapon = unitWeapon(attacker, i);

            if ((weapon == nullptr) || ((weapon->effect() == WeaponEffect::Barrage) && (target.altitude > 1)) ||
                (weapon->isSpecial() && (target.altitude != 0)))
            {
                continue;
            }

            if (gunnery::weaponSlotReaches(*weapon, target, &range))
            {
                value += targetValue(game.battlefield, Dice{game.random}, attacker, target, i);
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
        if (!hostile(battlefield, attacker.armyIndex, target.armyIndex) || (attacker.snapFireShots == 0) ||
            !attacker.isActive())
        {
            continue;
        }

        if (!hasLineOfSight(battlefield.map, target, attacker))
        {
            continue;
        }

        rateSnapFireBanks(game, target, attacker, best);
    }

    const bool moving = battlefield.battle->activity.is(BattleActivity::Moving);

    if ((best.unit == nullptr) || !fireBank(game, *best.unit, target, best.bank, true))
    {
        return false;
    }

    if (battlefield.currentPlayer == battlefield.viewer)
    {
        cancelUndo(battlefield);

        if (moving)
        {
            battlefield.battle->markerTime = marker_state::markerAbsent;
        }
    }

    return true;
}
