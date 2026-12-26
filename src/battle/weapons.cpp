#include "fl/battle/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <array>
#include <utility>

namespace weapons_rules
{

constexpr int pulsaMinimum = 12;

} // namespace weapons_rules

const Weapon * unitWeapon(const Unit * unit, int slot)
{
    const UnitType * unitType = unit->unitType;

    if ((slot < 0) || std::cmp_greater_equal(slot, unitType->count) || (unitType->weapons.at(slot) == -2))
    {
        return nullptr;
    }

    if ((unit->flags & unit_flag::titan) != 0U)
    {
        return unit->mounted.at(slot);
    }

    return unitType->weapons.at(slot) == -1 ? unit->replacement : unitType->weapon.at(slot);
}

bool weaponDisabled(const Unit * unit, int slot)
{
    return ((unit->flags & unit_flag::shielded) != 0U) && ((unit->disabled_slots & binary::bit(slot)) != 0U);
}

/* Deployment and AI use all banks, capped at twelve tiles. */
void weaponBounds(const Unit * unit, int * maximum, int * minimum)
{
    *minimum = *maximum = 0;

    for (int i = 0; std::cmp_less(i, unit->unitType->count); i++)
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

    *maximum = std::min(*maximum, weapons_rules::pulsaMinimum);
}

namespace
{

/* The third bank selects just one of a pair of mounts. */
bool limits(const Unit * unit, int bank, WeaponProfile * profile)
{
    const UnitType * unitType = unit->unitType;
    const std::array<int, 4> first = {{0, unitType->split, unitType->mount.front(), unitType->mount.at(1)}};
    int start = first.at(bank);
    int end = unitType->count;

    if ((bank != 0) && (start <= 0))
    {
        return false;
    }

    if ((bank == 0) && (unitType->split != 0))
    {
        end = unitType->split;
    }

    if (bank == 1)
    {
        if (unitType->mount.front() != 0)
        {
            end = unitType->mount.front();
        }
        else if (unitType->mount.at(1) != 0)
        {
            end = unitType->mount.at(1);
        }
    }

    if (bank == 2)
    {
        if ((unit->flags & unit_flag::alternateBank) != 0U)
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

WeaponProfile weaponProfile(const Unit & unit, int bank)
{
    WeaponProfile profile = {.end = -1, .bank = bank};

    if ((binary::masked(unit.uses, weapon_bank::all) == 0) || (static_cast<unsigned>(bank) >= 4))
    {
        return profile;
    }

    while (weapon_bank::value(unit.uses, bank) == 0)
    {
        bank = (bank + 1) % 4;
    }

    profile.bank = bank;

    if (!limits(&unit, bank, &profile))
    {
        return profile;
    }

    for (int i = profile.first; i < profile.end; i++)
    {
        if (weaponDisabled(&unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(&unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        profile.maximum = std::max<int>(weapon->range, profile.maximum);

        if (((weapon->flags & weapon_flag::classMask) == weapon_flag::indirectClass) ||
            ((weapon->flags & weapon_flag::indirect) != 0U))
        {
            profile.indirect = true;
        }

        if ((weapon->flags & weapon_flag::antiAir) != 0U)
        {
            profile.anti_air = true;
        }

        if ((weapon->flags & weapon_flag::minimumRange) != 0U)
        {
            profile.minimum = weapon->key == weapon_key::pulsaRokkit ? weapons_rules::pulsaMinimum : weapon->range / 4;
        }
    }

    return profile;
}
