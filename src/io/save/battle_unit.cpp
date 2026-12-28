#include "io/save/battle_unit.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/mounts.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/equipment.hpp"
#include "io/save/format.hpp"
#include "io/save/save_reader.hpp"
#include "io/save/squad_pose.hpp"
#include "io/save/unit_header.hpp"
#include <cstddef>

namespace save_io
{

namespace
{

constexpr int launcherUnit = 3122;
constexpr unsigned thirdShot = 0x100U;
constexpr unsigned extensionMask = unit_flag::squad | unit_flag::shielded | unit_flag::titan | unit_flag::aircraft;

unsigned unitExtension(int size, UnitClass unitClass)
{
    constexpr unsigned titanVehicle = unit_flag::shielded | unit_flag::titan;

    if (size > 1)
    {
        return unit_flag::squad;
    }

    switch (unitClass)
    {
        case UnitClass::Titan:
            return titanVehicle;

        case UnitClass::Walker:
        case UnitClass::SuperHeavy:
            return unit_flag::shielded;

        case UnitClass::Aircraft:
            return unit_flag::aircraft;

        default:
            return 0;
    }
}

bool checkSpentLauncher(const UnitType * unitType, const Unit * unit, UnitClass unitClass)
{
    if (((unit->flags & unit_flag::embarked) == 0U) || (unitClass == UnitClass::Infantry))
    {
        return true;
    }

    return (unitClass == UnitClass::Vehicle) && ((unitType->key == launcherUnit) || (unitType->key == unit_key::deathstrike)) &&
           (unit->snapFireShots == 0) && (binary::masked(unit->uses, ~thirdShot) == 0) &&
           (((unit->flags & unit_flag::noOrders) == 0U) || ((unit->uses == 0) && (unit->movement == 0)));
}

bool readPoseExtension(SaveReader & reader,
                       const Session & session,
                       const Catalog & catalog,
                       Random & rng,
                       Unit * unit,
                       UnitClass unitClass,
                       const UnitHeader & header)
{
    const UnitType * unitType = unit->unitType;
    const int size = squadSize(*unitType);
    const unsigned extension = unitExtension(size, unitClass);

    if ((unit->flags & extensionMask) != extension)
    {
        return false;
    }

    /* Hidden expendable launchers stay in their detachment. Refresh their third bank and
       movement next turn even though they cannot act. */
    if (!checkSpentLauncher(unitType, unit, unitClass))
    {
        return false;
    }

    if (size > 1)
    {
        makeSquad(*unit, CosmeticRandom{rng});
        unit->digging = header.frame == board::digPose;
        unit->dugIn = binary::masked(header.frame, slot_rules::dugInPose) != 0;
        return readSquadPose(reader, *unit, size);
    }

    if (unitClass == UnitClass::Aircraft)
    {
        return readAircraftPose(reader, session, *unit, header.frame, header.parked);
    }

    if (extension != 0U)
    {
        // Roll capacity even though the saved value replaces it: later draws depend on it.
        equipUnit(*unit, Dice{rng});
        return readEquipment(reader, *unit, catalog);
    }

    return (unitClass == UnitClass::LightVehicle) || (unitClass == UnitClass::Vehicle);
}

bool checkSaveUnit(int slot, const Session * session, bool regional, const Unit * unit, UnitClass unitClass)
{
    if (unitClass == UnitClass::Aircraft)
    {
        const bool eligible = canSaveAircraft(*session, *unit, regional, slot);

        if (!eligible || ((session->flags & session_flag::quickBattle) != 0))
        {
            return eligible;
        }
    }
    else if ((squadSize(*unit->unitType) == 1) && (unitClass != UnitClass::LightVehicle) && (unitClass != UnitClass::Walker) &&
             (unitClass != UnitClass::Vehicle) && (unitClass != UnitClass::SuperHeavy) && (unitClass != UnitClass::Titan))
    {
        return false;
    }

    if ((unitClass == UnitClass::Titan) && !validMounts(*unit))
    {
        return false;
    }

    if ((unit->unitType->key == unit_key::deathstrike) && (unit->replacement == nullptr))
    {
        return false;
    }

    return true;
}

} // namespace

void writeUnit(Writer & writer, const Unit & unit)
{
    writeUnitHeader(writer, unit, unitFrame(unit));

    if ((unit.flags & unit_flag::aircraft) != 0U)
    {
        writeAircraftPose(writer, unit);
    }

    if ((unit.flags & unit_flag::shielded) != 0U)
    {
        writeEquipment(writer, unit);
        return;
    }

    if ((unit.flags & unit_flag::squad) != 0U)
    {
        writeSquadPose(writer, unit);
    }
}

bool readUnit(SaveReader & reader,
              Session & session,
              const Catalog & catalog,
              Random & rng,
              const UnitType & type,
              DetachmentContext context,
              int unitSlot)
{
    if (static_cast<size_t>(session.count) >= session.units.size())
    {
        return reader.reject(LoadFailure::Damaged, "more than {} units", session.units.size());
    }

    Unit * unit = &session.units.at(session.count);
    unit->unitType = &type;
    unit->target = -1;
    unit->side = context.side;
    unit->detachment = context.index;

    const auto header = readUnitHeader(reader, session, catalog, *unit, unitSlot);

    if (!header)
    {
        return reader.reject(LoadFailure::Damaged, "the values of unit type {} don't fit", type.key);
    }

    const UnitClass unitClass = type.unitClass();

    if (!readPoseExtension(reader, session, catalog, rng, unit, unitClass, *header))
    {
        return reader.reject(LoadFailure::Damaged, "the figures or equipment of unit type {} don't fit", type.key);
    }

    if (unitClass == UnitClass::Titan)
    {
        combat::finishLaunch(*unit);
    }

    session.count++;
    return !reader.failed;
}

bool canSaveUnits(const Session & session, int slot, bool regional)
{
    for (int i = 0; i < session.count; i++)
    {
        const Unit * unit = &session.units.at(i);
        /* Do not replace a valid slot with a truncated specialist record while the unit extension
           cannot be read. */
        const UnitClass unitClass = unit->unitType->unitClass();

        if (unit->detached)
        {
            continue;
        }

        if (!checkSaveUnit(slot, &session, regional, unit, unitClass))
        {
            return false;
        }

        // Only boarding can't be interrupted. After loading, every other unit stands still.
        if (unit->transferAction != 0)
        {
            return false;
        }
    }

    return true;
}

} // namespace save_io
