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
#include "fl/io/save/save_game.hpp"
#include "fl/runtime.hpp"
#include "fl/session.hpp"
#include "io/save/aircraft_pose.hpp"
#include "io/save/detachment_header.hpp"
#include "io/save/equipment.hpp"
#include "io/save/format.hpp"
#include "io/save/load_log.hpp"
#include "io/save/squad_pose.hpp"
#include "io/save/unit_header.hpp"
#include <cstddef>
#include <cstdint>
#include <utility>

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

// An expendable launcher stays in its detachment without being shown. Its third weapon and its
// movement are refreshed next turn even though it cannot act.
void restoreSpentLauncher(LoadLog & log, Unit & unit, UnitClass unitClass)
{
    if ((unit.flags & unit_flag::embarked) == 0U)
    {
        return;
    }

    const int key = unit.unitType->key;

    if ((unitClass != UnitClass::Vehicle) || ((key != launcherUnit) && (key != unit_key::deathstrike)))
    {
        log.repair("unit type {} was hidden", key);
        unit.flags &= ~unit_flag::embarked;
        return;
    }

    const bool finished = (unit.flags & unit_flag::noOrders) != 0U;
    const int uses = finished ? 0 : binary::masked(unit.uses, thirdShot);
    const int movement = finished ? 0 : unit.movement;
    log.replace("snap fire of a launcher", std::exchange(unit.snapFireShots, 0), 0);
    log.replace("shots of a launcher", std::exchange(unit.uses, uses), uses);
    log.replace("movement of a launcher", std::exchange(unit.movement, movement), movement);
}

bool restorePose(LoadLog & log,
                 const SavedUnit & saved,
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
        return log.reject(LoadFailure::Damaged, "flags {:#x} for unit type {}", unit->flags, unitType->key);
    }

    if (size > 1)
    {
        makeSquad(*unit, CosmeticRandom{rng});
        unit->digging = header.frame == board::digPose;
        unit->dugIn = binary::masked(header.frame, slot_rules::dugInPose) != 0;

        if (!saved.squad)
        {
            return false;
        }

        restoreSquadPose(log, *saved.squad, *unit, size);
        return true;
    }

    restoreSpentLauncher(log, *unit, unitClass);

    if (unitClass == UnitClass::Aircraft)
    {
        return saved.aircraft && restoreAircraftPose(log, *saved.aircraft, session, *unit, header.frame, header.parked);
    }

    if (extension != 0U)
    {
        // Roll capacity even though the saved value replaces it: later draws depend on it.
        equipUnit(*unit, Dice{rng});
        return restoreEquipment(log, saved, *unit, catalog);
    }

    return (unitClass == UnitClass::LightVehicle) || (unitClass == UnitClass::Vehicle);
}

bool checkSaveUnit(int slot, const Session * session, const Unit * unit, UnitClass unitClass)
{
    if (unitClass == UnitClass::Aircraft)
    {
        const bool eligible = canSaveAircraft(*session, *unit, slot);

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

SavedUnit captureUnit(const Unit & unit)
{
    const auto has = [&unit](uint32_t flag) { return (unit.flags & flag) != 0U; };
    SavedUnit saved{.unit = captureUnitHeader(unit, unitFrame(unit))};

    if (has(unit_flag::aircraft))
    {
        saved.aircraft = captureAircraftPose(unit);
    }

    if (has(unit_flag::shielded))
    {
        saved.equipment = captureEquipment(unit);

        if (has(unit_flag::titan))
        {
            saved.titan = captureTitan(unit);
        }
    }
    else if (has(unit_flag::squad))
    {
        saved.squad = captureSquadPose(unit);
    }

    return saved;
}

bool restoreUnit(LoadLog & log,
                 const SavedUnit & saved,
                 Session & session,
                 const Catalog & catalog,
                 Random & rng,
                 const UnitType & type,
                 DetachmentContext context,
                 int unitSlot)
{
    if (static_cast<size_t>(session.count) >= session.units.size())
    {
        return log.reject(LoadFailure::Damaged, "more than {} units", session.units.size());
    }

    Unit * unit = &session.units.at(session.count);
    unit->unitType = &type;
    unit->target = -1;
    unit->side = context.side;
    unit->detachment = context.index;

    const auto header = restoreUnitHeader(log, saved.unit, session, catalog, *unit, unitSlot);

    if (!header)
    {
        return log.reject(LoadFailure::Damaged, "the values of unit type {} don't fit", type.key);
    }

    const UnitClass unitClass = type.unitClass();

    if (!restorePose(log, saved, session, catalog, rng, unit, unitClass, *header))
    {
        return log.reject(LoadFailure::Damaged, "the figures or equipment of unit type {} don't fit", type.key);
    }

    if (unitClass == UnitClass::Titan)
    {
        combat::finishLaunch(*unit);
    }

    session.count++;
    return true;
}

bool canSaveUnits(const Session & session, int slot)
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

        if (!checkSaveUnit(slot, &session, unit, unitClass))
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
