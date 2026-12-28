#include "io/save/aircraft_pose.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "fl/session.hpp"
#include "io/save/load_log.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>

namespace save_io
{

namespace
{

constexpr int parkedRow = -2;

bool isStrikeCraft(const Unit & unit)
{
    return (unit.unitType->flags & unit_type_flag::strikeCraft) != 0U;
}

// Whether the unit was set up as the kind of aircraft its type describes.
bool matchesType(const Unit & unit)
{
    return isStrikeCraft(unit) == ((unit.flags & unit_flag::strikeCraft) != 0U);
}

// The off-map cell can put an unused aircraft above cruise altitude.
int parkedAltitude(const Unit & unit)
{
    constexpr int flightClearance = 32;
    return std::max(board::cruiseAltitude, unit.flightFloor + flightClearance);
}

bool restoreParkedPose(const Session & session, Unit & unit, int frame, uint32_t altitude)
{
    if (unit.position.y != parkedRow)
    {
        return false;
    }

    // Recalled craft retain their return pose independently of logical facing.
    constexpr int east = 2;
    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const int returning = board::standing(quick && !defends(session, unit.side) ? board::west : east);

    if ((frame == returning) && (quick || (session.round >= 2)) && (altitude == board::cruiseAltitude))
    {
        unit.recallFrame = frame;
        return true;
    }

    return std::cmp_equal(altitude, parkedAltitude(unit));
}

bool validFlightLevel(const Session & session, const Unit & unit, uint32_t altitude)
{
    if ((altitude > board::cruiseAltitude) || ((altitude % board::elevationStep) != 0U))
    {
        return false;
    }

    // Other aircraft can land and stay on the map between turns.
    if (!isStrikeCraft(unit))
    {
        return true;
    }

    const bool quick = (session.flags & session_flag::quickBattle) != 0;
    const bool opening = (session.flags & session_flag::opening) != 0;
    return (altitude != 0U) && (quick || (opening && (altitude < board::cruiseAltitude)));
}

} // namespace

bool canSaveAircraft(const Session & session, const Unit & unit, int slot)
{
    if (!isStrikeCraft(unit) || !matchesType(unit))
    {
        return matchesType(unit);
    }

    const bool parked = (unit.flags & unit_flag::destroyed) != 0U;

    if ((session.flags & session_flag::quickBattle) != 0)
    {
        return parked ? ((unit.position.x == 0) && (unit.position.y == parkedRow)) : session.battle->sortie == &unit;
    }

    if ((session.flags & session_flag::opening) != 0)
    {
        return true;
    }

    return (slot == 0) || parked;
}

battle_file::AircraftRecord captureAircraftPose(const Unit & unit)
{
    return {.altitude = static_cast<uint32_t>(unit.altitude)};
}

bool isParkedAircraft(const Session & session, const Unit & unit)
{
    const bool enemyForce = (unit.side != session.viewer) && (session.forceCount != 0);
    return (((session.flags & session_flag::quickBattle) != 0) || enemyForce) && isStrikeCraft(unit) &&
           ((unit.flags & unit_flag::destroyed) != 0U);
}

void parkAircraft(const Session & session, Unit & unit)
{
    unit.flags |= unit_flag::noOrders | unit_flag::destroyed;
    unit.position.x = 0;
    unit.position.y = parkedRow;
    unit.route = Route{.goal = unit.position};
    unit.flightFloor = binary::masked(mapCell(session.map, 0, parkedRow)->feature, board::heightMask);
    unit.altitude = parkedAltitude(unit);
}

bool restoreAircraftPose(LoadLog & log,
                         const battle_file::AircraftRecord & record,
                         const Session & session,
                         Unit & unit,
                         int frame,
                         bool parked)
{
    const uint32_t altitude = record.altitude;
    const Cell & cell = *mapCell(session.map, unit.position.x, unit.position.y);
    unit.flightFloor = binary::masked(cell.feature, board::heightMask);

    const bool valid = parked ? restoreParkedPose(session, unit, frame, altitude) : validFlightLevel(session, unit, altitude);

    if (!valid)
    {
        return log.reject(LoadFailure::Damaged, "altitude {} at {}, {}", altitude, unit.position.x, unit.position.y);
    }

    if (!matchesType(unit))
    {
        return log.reject(LoadFailure::Damaged, "flags {:#x}", unit.flags);
    }

    unit.altitude = static_cast<int>(altitude);
    return true;
}

} // namespace save_io
