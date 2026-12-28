#include "fl/battle/weapons.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <array>
#include <utility>

namespace
{

constexpr int pulsaMinimum = 12;

} // namespace

const Weapon * unitWeapon(const Unit & unit, int weaponSlotIndex)
{
    const UnitType * unitType = unit.unitType;

    if ((weaponSlotIndex < 0) || std::cmp_greater_equal(weaponSlotIndex, unitType->count) ||
        (unitType->weapons.at(weaponSlotIndex) == -2))
    {
        return nullptr;
    }

    if (unit.isTitan())
    {
        return unit.weaponSlots.at(weaponSlotIndex);
    }

    return unitType->weapons.at(weaponSlotIndex) == -1 ? unit.replacement : unitType->weapon.at(weaponSlotIndex);
}

bool weaponDisabled(const Unit & unit, int weaponSlotIndex)
{
    return ((unit.flags & unit_flag::multipleHits) != 0U) &&
           ((unit.disabledWeaponSlotsAndDrive & binary::bit(weaponSlotIndex)) != 0U);
}

void weaponBounds(const Unit & unit, int * maximum, int * minimum)
{
    *minimum = *maximum = 0;

    for (int i = 0; std::cmp_less(i, unit.unitType->count); i++)
    {
        if (weaponDisabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        *maximum = std::max<int>(weapon->range, *maximum);

        if ((weapon->flags & weapon_flag::minimumRange) != 0U)
        {
            *minimum = weapon->range / 4;
        }
    }

    *maximum = std::min(*maximum, pulsaMinimum);
}

namespace
{

bool findBank(const Unit & unit, int bank, WeaponBank * profile)
{
    const UnitType * unitType = unit.unitType;
    int start = unitType->firstWeaponSlot(bank);
    int end = unitType->count;

    if ((bank != weapon_bank::primary) && (start <= 0))
    {
        return false;
    }

    if ((bank == weapon_bank::primary) && (unitType->split != 0))
    {
        end = unitType->split;
    }

    if (bank == weapon_bank::secondary)
    {
        if (unitType->lastBankStarts.front() != 0)
        {
            end = unitType->lastBankStarts.front();
        }
        else if (unitType->lastBankStarts.at(1) != 0)
        {
            end = unitType->lastBankStarts.at(1);
        }
    }

    if (bank == weapon_bank::oneShot)
    {
        if ((unit.flags & unit_flag::alternateWeaponSlot) != 0U)
        {
            start++;
        }

        end = start + 1;
    }

    if ((start >= end) || std::cmp_greater(end, unitType->count))
    {
        return false;
    }

    profile->first = start;
    profile->end = end;
    return true;
}

} // namespace

WeaponBank weaponBank(const Unit & unit, int bank)
{
    WeaponBank profile = {.end = -1, .bank = bank};

    if ((binary::masked(unit.shotsRemaining, weapon_bank::all) == 0) || (static_cast<unsigned>(bank) >= weapon_bank::banks))
    {
        return profile;
    }

    while (weapon_bank::value(unit.shotsRemaining, bank) == 0)
    {
        bank = (bank + 1) % weapon_bank::banks;
    }

    profile.bank = bank;

    if (!findBank(unit, bank, &profile))
    {
        return profile;
    }

    for (int i = profile.first; i < profile.end; i++)
    {
        if (weaponDisabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        profile.maximum = std::max<int>(weapon->range, profile.maximum);

        if (!weapon->needsLineOfSight())
        {
            profile.indirect = true;
        }

        if ((weapon->flags & weapon_flag::antiAir) != 0U)
        {
            profile.antiAir = true;
        }

        if ((weapon->flags & weapon_flag::minimumRange) != 0U)
        {
            profile.minimum = weapon->effect() == WeaponEffect::PulsaRokkit ? pulsaMinimum : weapon->range / 4;
        }
    }

    return profile;
}
