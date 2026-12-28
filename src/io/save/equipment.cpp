#include "io/save/equipment.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/mounts.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/writer.hpp"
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

bool readTitanEquipment(SaveReader & reader, Unit & unit, const Catalog & catalog)
{
    const UnitType & type = *unit.unitType;

    for (const int quantity : unit.quantity)
    {
        if (dword(&reader) != static_cast<uint32_t>(quantity))
        {
            return false;
        }
    }

    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        const int key = binary::signedDword(&reader);
        const bool configurable =
            std::cmp_less(i, type.count) && ((type.flags & unit_type_flag::configurable) != 0U) && (type.weapons.at(i) == -1);

        if (configurable)
        {
            if (!mountWeapon(&catalog, unit, i, key))
            {
                return false;
            }
        }
        else if (key != mountedKey(unit, i))
        {
            return false;
        }
    }

    // The saved pages override mount defaults. Art loading validates the SET page IDs.
    for (auto & page : unit.pages)
    {
        const uint32_t saved = dword(&reader);

        if (saved > INT16_MAX)
        {
            return false;
        }

        page = static_cast<int16_t>(saved);
    }

    restoreDamagedChannels(unit);
    return !reader.failed && validMounts(unit);
}

} // namespace

void writeEquipment(Writer & writer, const Unit & unit)
{
    put8(&writer, unit.capacity);
    put8(&writer, unit.shieldsDown);
    put8(&writer, unit.damage);
    put8(&writer, unit.equipmentReserved);
    put16(&writer, unit.disabledSlots);
    put16(&writer, unit.markedSlots);

    if ((unit.flags & unit_flag::titan) == 0U)
    {
        return;
    }

    for (const int quantity : unit.quantity)
    {
        put32(&writer, quantity);
    }

    for (int i = 0; i < slot_rules::mountSlots; i++)
    {
        put32(&writer, mountedKey(unit, i));
    }

    for (const auto page : unit.pages)
    {
        put32(&writer, page);
    }
}

bool readEquipment(SaveReader & reader, Unit & unit, const Catalog & catalog)
{
    constexpr unsigned driveMask = 0xc000U;
    const UnitType & type = *unit.unitType;
    unit.capacity = byte(&reader);
    unit.shieldsDown = byte(&reader);
    unit.damage = byte(&reader);
    unit.equipmentReserved = byte(&reader);
    unit.disabledSlots = word(&reader);
    unit.markedSlots = word(&reader);

    const unsigned allowedSlots = driveMask | (binary::bit(type.count) - 1);

    if (!validCapacity(unit.capacity, type) || (unit.shieldsDown > unit.capacity) ||
        std::cmp_greater_equal(unit.damage, type.limit) || (((unit.markedSlots | unit.disabledSlots) & ~allowedSlots) != 0U))
    {
        return false;
    }

    if ((unit.flags & unit_flag::titan) == 0U)
    {
        return !reader.failed;
    }

    return validBanks(unit) && readTitanEquipment(reader, unit, catalog);
}

} // namespace save_io
