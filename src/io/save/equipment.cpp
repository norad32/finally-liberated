#include "io/save/equipment.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapon_slots.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/io/save/save_game.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace save_io
{

namespace
{

static_assert(record_size::weaponSlots == slot_rules::weaponSlots);
static_assert(game_limits::spritePages == slot_rules::pageSlots);

int slotWeaponKey(const Unit & unit, int weaponSlotIndex)
{
    if (std::cmp_greater_equal(weaponSlotIndex, unit.unitType->count))
    {
        return 0;
    }

    const auto * weapon = unit.weaponSlots.at(weaponSlotIndex);
    return weapon != nullptr ? weapon->key : -1;
}

bool validShields(int shields, const UnitType & type)
{
    const int base = binary::signExtend(type.shields);

    if (base >= 0)
    {
        return shields == base;
    }

    return (shields > -base) && (shields <= board::dieSides - base);
}

bool validBanks(const Unit & unit)
{
    const UnitType & type = *unit.unitType;
    const std::array<int, 4> banks{0, type.split, type.lastBankStarts.front(), type.lastBankStarts.at(1)};

    // Each bank has its own nibble. Bank three never reacts.
    for (int i = 0; std::cmp_less(i, banks.size()); i++)
    {
        const int shotsRemaining = weapon_bank::value(unit.shotsRemaining, i);
        const int shots = weapon_bank::value(unit.snapFireShots, i);
        const bool empty = (i != 0) && (banks.at(i) == 0);

        if ((empty && ((shotsRemaining != 0) || (shots != 0))) || (shotsRemaining > (i == weapon_bank::oneShot ? 1 : 2)) ||
            (shots > (i == weapon_bank::oneShot ? 0 : 1)))
        {
            return false;
        }
    }

    return true;
}

void restoreDamagedSystems(Unit & unit)
{
    constexpr unsigned layerMask = 0xff00U;
    constexpr unsigned systemMask = 31U;
    const UnitType & type = *unit.unitType;

    for (int i = 0; std::cmp_less(i, type.count); i++)
    {
        if ((unit.markedWeaponSlotsAndDrive & binary::bit(i)) == 0U)
        {
            continue;
        }

        // Entry zero is the smoke anchor. Only the first active layer for a weapon slot counts.
        for (size_t j = 1; j < type.damage.size(); j++)
        {
            const uint32_t layer = type.damage.at(j);

            if (((layer & layerMask) != 0U) && (static_cast<int8_t>(layer >> binary::wordBits) == i))
            {
                unit.damagedSystems |= binary::bit((layer >> binary::highByteShift) & systemMask);
                break;
            }
        }
    }
}

bool restoreTitan(LoadLog & log, const battle_file::TitanRecord & record, Unit & unit, const Catalogue & catalogue)
{
    const UnitType & type = *unit.unitType;

    if (record.quantity != unit.quantity)
    {
        return log.reject(LoadFailure::Damaged, "other weapon counts than unit type {}", type.key);
    }

    for (int i = 0; i < slot_rules::weaponSlots; i++)
    {
        const int key = record.weapons.at(i);
        const bool hasOptionalWeapons = std::cmp_less(i, type.count) &&
                                        ((type.flags & unit_type_flag::hasOptionalWeapons) != 0U) && (type.weapons.at(i) == -1);

        if (hasOptionalWeapons)
        {
            if (!setSlotWeapon(&catalogue, unit, i, key))
            {
                return log.reject(LoadFailure::ContentMissing, "unknown weapon {}", key);
            }
        }
        else if (!log.expect("weapon", key, slotWeaponKey(unit, i)))
        {
            return false;
        }
    }

    if (std::ranges::any_of(record.pages, [](uint32_t page) { return page > INT16_MAX; }))
    {
        return false;
    }

    std::ranges::transform(record.pages, unit.pages.begin(), [](uint32_t page) { return static_cast<int16_t>(page); });
    restoreDamagedSystems(unit);
    return validWeaponSlots(unit);
}

} // namespace

battle_file::EquipmentRecord captureEquipment(const Unit & unit)
{
    battle_file::EquipmentRecord record;
    record.shields = unit.shields;
    record.shieldsDown = unit.shieldsDown;
    record.hitsTaken = unit.hitsTaken;
    record.reserved = unit.equipmentReserved;
    record.disabledWeaponSlotsAndDrive = unit.disabledWeaponSlotsAndDrive;
    record.markedWeaponSlotsAndDrive = unit.markedWeaponSlotsAndDrive;
    return record;
}

battle_file::TitanRecord captureTitan(const Unit & unit)
{
    battle_file::TitanRecord titan;
    titan.quantity = unit.quantity;

    for (int i = 0; i < slot_rules::weaponSlots; i++)
    {
        titan.weapons.at(i) = slotWeaponKey(unit, i);
    }

    std::ranges::copy(unit.pages, titan.pages.begin());
    return titan;
}

bool restoreEquipment(LoadLog & log, const SavedUnit & saved, Unit & unit, const Catalogue & catalogue)
{
    constexpr unsigned driveMask = 0xc000U;
    const UnitType & type = *unit.unitType;
    const auto & record = saved.equipment;

    if (!record)
    {
        return false;
    }

    unit.shields = record->shields;
    unit.shieldsDown = record->shieldsDown;
    unit.hitsTaken = record->hitsTaken;
    unit.equipmentReserved = record->reserved;
    unit.disabledWeaponSlotsAndDrive = record->disabledWeaponSlotsAndDrive;
    unit.markedWeaponSlotsAndDrive = record->markedWeaponSlotsAndDrive;

    const unsigned allowedDamageFlags = driveMask | (binary::bit(type.count) - 1);

    if (!validShields(unit.shields, type))
    {
        return log.reject(LoadFailure::Damaged, "{} shields for unit type {}", unit.shields, type.key);
    }

    if ((unit.shieldsDown > unit.shields) || std::cmp_greater_equal(unit.hitsTaken, type.hits))
    {
        return log.reject(LoadFailure::Damaged,
                          "{} of {} shields down, damage {} of {}",
                          unit.shieldsDown,
                          unit.shields,
                          unit.hitsTaken,
                          type.hits);
    }

    if (((unit.markedWeaponSlotsAndDrive | unit.disabledWeaponSlotsAndDrive) & ~allowedDamageFlags) != 0U)
    {
        return log.reject(LoadFailure::Damaged,
                          "damaged weapons {:#x}, {:#x}",
                          unit.markedWeaponSlotsAndDrive,
                          unit.disabledWeaponSlotsAndDrive);
    }

    if ((unit.flags & unit_flag::titan) == 0U)
    {
        return true;
    }

    if (!validBanks(unit))
    {
        return log.reject(LoadFailure::Damaged, "shots {:#x}, snap fire {:#x}", unit.shotsRemaining, unit.snapFireShots);
    }

    return saved.titan && restoreTitan(log, *saved.titan, unit, catalogue);
}

} // namespace save_io
