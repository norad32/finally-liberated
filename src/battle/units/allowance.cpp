#include "fl/battle/allowance.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <optional>

namespace
{

constexpr unsigned resetOrders = initialOrders | unit_flag::routMovePending | unit_flag::inCloseCombat | unit_flag::done;

} // namespace

// Gives a unit its movement and shots for a turn. The One Shot bank is a single-use weapon slot and
// never allows Snap Fire.
void refreshAllowance(Unit & unit, int turn, std::optional<Dice> dice)
{
    const UnitType * unitType = unit.unitType;
    unit.shotsRemaining = 0;

    if (turn == 1)
    {
        unit.flags |= weapon_bank::nibble << binary::highByteShift;
        unit.snapFireShots = 0;
    }

    for (int i = 0; i < 4; i++)
    {
        const int index = unitType->firstWeaponSlot(i);
        const Weapon * weapon = unitWeapon(unit, index);

        if (((i != 0) && (index == 0)) || (weapon == nullptr) ||
            ((unit.disabledWeaponSlotsAndDrive & binary::bit(index)) != 0U))
        {
            continue;
        }

        const unsigned ready = binary::bit(static_cast<int>(binary::highByteShift) + i);

        if (((weapon->flags & weapon_flag::reloads) != 0U) && ((unit.flags & ready) == 0U))
        {
            unit.flags |= ready;
            continue;
        }

        constexpr uint32_t otherClasses = weapon_flag::effectClass | weapon_flag::specialClass;
        const bool barrage = ((weapon->flags & weapon_flag::indirectClass) != 0U) && ((weapon->flags & otherClasses) == 0U);
        const bool singleShot = (i == weapon_bank::oneShot) ||
                                ((unit.disabledWeaponSlotsAndDrive & drive_flag::damaged) != 0U) ||
                                ((unitType->flags & unit_type_flag::strikeCraft) != 0U) || barrage;
        unit.shotsRemaining =
            static_cast<int>(static_cast<unsigned>(unit.shotsRemaining) | ((singleShot ? 1U : 2U) << weapon_bank::shift(i)));

        if (!singleShot && (turn == 1))
        {
            unit.snapFireShots = static_cast<int>(static_cast<unsigned>(unit.snapFireShots) | (1U << weapon_bank::shift(i)));
        }
    }

    unit.movementPoints = unitType->halfMovementRate * 2;

    if (dice && ((unitType->flags & unit_type_flag::variableSpeed) != 0U))
    {
        unit.movementPoints += (dice->roll("update_pose:1") % board::dieSides) + 1;
    }

    if ((unit.disabledWeaponSlotsAndDrive & drive_flag::destroyed) != 0U)
    {
        unit.movementPoints = 0;
    }
    else if ((unit.disabledWeaponSlotsAndDrive & drive_flag::damaged) != 0U)
    {
        unit.movementPoints /= 2;
    }

    unit.flags = (unit.flags & ~resetOrders) | initialOrders;
    unit.engagements = 0;
}
