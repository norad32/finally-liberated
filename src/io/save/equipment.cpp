#include "io/save/equipment.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/mounts.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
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

// Titan records include every slot, even for units with fewer weapons.
static_assert(record_size::weaponSlots == slot_rules::mountSlots);
static_assert(game_limits::spritePages == slot_rules::pageSlots);

int mountedKey(const Unit & unit, int slot)
{
    if (std::cmp_greater_equal(slot, unit.unitType->count))
    {
        return 0;
    }

    const auto * weapon = unit.mounted.at(slot);
    return weapon != nullptr ? weapon->key : -1;
}

bool validCapacity(int capacity, const UnitType & type)
{
    const int base = binary::signExtend(type.capacity);

    if (base >= 0)
    {
        return capacity == base;
    }

    // A negative base adds a die roll. The saved roll can differ from the new one.
    return (capacity > -base) && (capacity <= board::dieSides - base);
}

bool validBanks(const Unit & unit)
{
    const UnitType & type = *unit.unitType;
    const std::array<int, 4> banks{0, type.split, type.mount.front(), type.mount.at(1)};
    constexpr int thirdBank = 2;

    // Each bank has its own nibble. Bank three never reacts.
    for (int i = 0; std::cmp_less(i, banks.size()); i++)
    {
        const int uses = weapon_bank::value(unit.uses, i);
        const int shots = weapon_bank::value(unit.snapFireShots, i);
        const bool empty = (i != 0) && (banks.at(i) == 0);

        if ((empty && ((uses != 0) || (shots != 0))) || (uses > (i == thirdBank ? 1 : 2)) || (shots > (i == thirdBank ? 0 : 1)))
        {
            return false;
        }
    }

    return true;
}

void restoreDamagedChannels(Unit & unit)
{
    constexpr unsigned layerMask = 0xff00U;
    constexpr unsigned channelMask = 31U;
    const UnitType & type = *unit.unitType;

    for (int i = 0; std::cmp_less(i, type.count); i++)
    {
        if ((unit.markedSlots & binary::bit(i)) == 0U)
        {
            continue;
        }

        // Entry zero is the smoke anchor. Only the first active layer for a mount counts.
        for (size_t j = 1; j < type.damage.size(); j++)
        {
            const uint32_t layer = type.damage.at(j);

            if (((layer & layerMask) != 0U) && (static_cast<int8_t>(layer >> binary::wordBits) == i))
            {
                unit.damagedChannels |= binary::bit((layer >> binary::highByteShift) & channelMask);
                break;
            }
        }
    }
}

bool restoreTitan(LoadLog & log, const battle_file::TitanRecord & record, Unit & unit, const Catalog & catalog)
{
    const UnitType & type = *unit.unitType;

    if (record.quantity != unit.quantity)
    {
        return log.reject(LoadFailure::Damaged, "other weapon counts than unit type {}", type.key);
    }

    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        const int key = record.weapons.at(i);
        const bool configurable =
            std::cmp_less(i, type.count) && ((type.flags & unit_type_flag::configurable) != 0U) && (type.weapons.at(i) == -1);

        if (configurable)
        {
            if (!mountWeapon(&catalog, unit, i, key))
            {
                return log.reject(LoadFailure::ContentMissing, "unknown weapon {}", key);
            }
        }
        else if (!log.expect("weapon", key, mountedKey(unit, i)))
        {
            return false;
        }
    }

    // The saved pages override mount defaults. Art loading validates the SET page IDs.
    if (std::ranges::any_of(record.pages, [](uint32_t page) { return page > INT16_MAX; }))
    {
        return false;
    }

    std::ranges::transform(record.pages, unit.pages.begin(), [](uint32_t page) { return static_cast<int16_t>(page); });
    restoreDamagedChannels(unit);
    return validMounts(unit);
}

} // namespace

battle_file::EquipmentRecord captureEquipment(const Unit & unit)
{
    battle_file::EquipmentRecord record;
    record.capacity = unit.capacity;
    record.shieldsDown = unit.shieldsDown;
    record.damage = unit.damage;
    record.reserved = unit.equipmentReserved;
    record.disabledSlots = unit.disabledSlots;
    record.markedSlots = unit.markedSlots;
    return record;
}

battle_file::TitanRecord captureTitan(const Unit & unit)
{
    battle_file::TitanRecord titan;
    titan.quantity = unit.quantity;

    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        titan.weapons.at(i) = mountedKey(unit, i);
    }

    std::ranges::copy(unit.pages, titan.pages.begin());
    return titan;
}

bool restoreEquipment(LoadLog & log, const SavedUnit & saved, Unit & unit, const Catalog & catalog)
{
    constexpr unsigned driveMask = 0xc000U;
    const UnitType & type = *unit.unitType;
    const auto & record = saved.equipment;

    if (!record)
    {
        return false;
    }

    unit.capacity = record->capacity;
    unit.shieldsDown = record->shieldsDown;
    unit.damage = record->damage;
    unit.equipmentReserved = record->reserved;
    unit.disabledSlots = record->disabledSlots;
    unit.markedSlots = record->markedSlots;

    const unsigned allowedSlots = driveMask | (binary::bit(type.count) - 1);

    if (!validCapacity(unit.capacity, type))
    {
        return log.reject(LoadFailure::Damaged, "{} shields for unit type {}", unit.capacity, type.key);
    }

    if ((unit.shieldsDown > unit.capacity) || std::cmp_greater_equal(unit.damage, type.limit))
    {
        return log.reject(LoadFailure::Damaged,
                          "{} of {} shields down, damage {} of {}",
                          unit.shieldsDown,
                          unit.capacity,
                          unit.damage,
                          type.limit);
    }

    if (((unit.markedSlots | unit.disabledSlots) & ~allowedSlots) != 0U)
    {
        return log.reject(LoadFailure::Damaged, "damaged weapons {:#x}, {:#x}", unit.markedSlots, unit.disabledSlots);
    }

    if ((unit.flags & unit_flag::titan) == 0U)
    {
        return true;
    }

    if (!validBanks(unit))
    {
        return log.reject(LoadFailure::Damaged, "shots {:#x}, snap fire {:#x}", unit.uses, unit.snapFireShots);
    }

    return saved.titan && restoreTitan(log, *saved.titan, unit, catalog);
}

} // namespace save_io
