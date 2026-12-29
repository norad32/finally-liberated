#include "io/save/flyer_pose.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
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

bool matchesType(const Unit & unit)
{
    return isStrikeCraft(unit) == ((unit.flags & unit_flag::strikeCraft) != 0U);
}

// The off-map tile can put an unused flyer above cruise altitude.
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
    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const int returning = board::standing(quickBattle && !defends(session, unit.armyIndex) ? board::west : east);

    if ((frame == returning) && (quickBattle || (session.turn >= 2)) && (altitude == board::cruiseAltitude))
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

    if (!isStrikeCraft(unit))
    {
        return true;
    }

    const bool quickBattle = (session.flags & session_flag::quickBattle) != 0;
    const bool opening = (session.flags & session_flag::opening) != 0;
    return (altitude != 0U) && (quickBattle || (opening && (altitude < board::cruiseAltitude)));
}

} // namespace

bool canSaveFlyer(const Session & session, const Unit & unit, int saveSlotNumber)
{
    if (!isStrikeCraft(unit) || !matchesType(unit))
    {
        return matchesType(unit);
    }

    const bool parked = (unit.flags & unit_flag::destroyed) != 0U;

    if ((session.flags & session_flag::quickBattle) != 0)
    {
        return parked ? ((unit.position.x == 0) && (unit.position.y == parkedRow)) : session.battle->airStrikeUnit == &unit;
    }

    if ((session.flags & session_flag::opening) != 0)
    {
        return true;
    }

    return (saveSlotNumber == 0) || parked;
}

battle_file::FlyerRecord captureFlyerPose(const Unit & unit)
{
    return {.altitude = static_cast<uint32_t>(unit.altitude)};
}

bool isParkedFlyer(const Session & session, const Unit & unit)
{
    const bool enemyArmy = (unit.armyIndex != session.viewer) && (session.campaignRegimentCount != 0);
    return (((session.flags & session_flag::quickBattle) != 0) || enemyArmy) && isStrikeCraft(unit) &&
           ((unit.flags & unit_flag::destroyed) != 0U);
}

void parkFlyer(const Session & session, Unit & unit)
{
    unit.flags |= unit_flag::done | unit_flag::destroyed;
    unit.position.x = 0;
    unit.position.y = parkedRow;
    unit.route = Route{.goal = unit.position};
    unit.flightFloor = binary::masked(mapTile(session.map, 0, parkedRow)->feature, board::heightMask);
    unit.altitude = parkedAltitude(unit);
}

bool restoreFlyerPose(LoadLog & log,
                      const battle_file::FlyerRecord & record,
                      const Session & session,
                      Unit & unit,
                      int frame,
                      bool parked)
{
    const uint32_t altitude = record.altitude;
    const Tile & tile = *mapTile(session.map, unit.position.x, unit.position.y);
    unit.flightFloor = binary::masked(tile.feature, board::heightMask);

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
