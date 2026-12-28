#include "battle/weapons/gunnery.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/weapons/recoil.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <utility>

/* Anti-air weapon slots share a running distance. Each halves the distance inherited by later
   weapon slots, even on a miss. */
bool gunnery::weaponSlotReaches(const Weapon & weapon, const Unit & unit, int * range)
{
    if ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U)
    {
        if ((weapon.flags & weapon_flag::antiAir) != 0U)
        {
            *range /= 2;
        }
        else if (*range > combat::strikeRange)
        {
            return false;
        }
    }

    return weaponReaches(weapon, *range);
}

bool gunnery::hasRoom(const Battle & battle, int shots)
{
    return std::cmp_less_equal(battle.shotCount + shots, battle.shots.size());
}

void gunnery::spendWeapon(Unit & unit, int bank, bool isSnapFire)
{
    const int cost = weapon_bank::cost(bank);
    unit.flags &= ~binary::bit(static_cast<int>(binary::highByteShift) + bank);

    if (bank == weapon_bank::oneShot)
    {
        unit.flags |= unit_flag::oneShotBankUsed;
    }

    if (isSnapFire)
    {
        unit.snapFireShots -= cost;
        return;
    }

    const bool last = weapon_bank::value(unit.shotsRemaining, bank) == 1;
    unit.shotsRemaining -= cost;

    if (unit.isFlyer())
    {
        return;
    }

    if ((bank == weapon_bank::oneShot) || (last && ((unit.flags & unit_flag::moveOrFire) != 0U)))
    {
        unit.movementPoints = 0;
    }
    else if ((unit.flags & unit_flag::fireAndMove) != 0U)
    {
        unit.movementPoints -= unit.unitType->halfMovementRate;

        unit.movementPoints = std::max(unit.movementPoints, 0);

        unit.flags &= ~unit_flag::fireAndMove;
    }
}

void gunnery::spendDetachmentShots(const Unit & attacker, Battlefield & battlefield, const Weapon & weapon)
{
    if ((weapon.flags & weapon_flag::groupFire) == 0U)
    {
        return;
    }

    for (Unit & other : battlefield.allUnits())
    {
        if (sameDetachment(other, attacker) && !other.detached)
        {
            other.shotsRemaining = 0;
        }
    }
}

void gunnery::finishFiring(BattleGame & game, Unit & unit, int bank, bool isSnapFire)
{
    Battlefield & battlefield = game.battlefield;

    if (unit.timing->charge.front().count != 0)
    {
        combat::startCharge(game, unit);
    }
    else
    {
        combat::startRecoil(game, unit, bank);
    }

    if (!isSnapFire)
    {
        battlefield.battle->bank = weaponBank(unit, battlefield.battle->bank).bank;
    }

    unit.flags |= unit_flag::acted;
    battlefield.detachmentActivated = 1;
}
