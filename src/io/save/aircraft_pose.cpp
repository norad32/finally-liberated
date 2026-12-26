#include "io/save/aircraft_pose.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include "io/save/writer.hpp"
#include <algorithm>
#include <cstdint>
#include <utility>

namespace save_io
{

namespace
{

// The strike flag stays set in flight. Parked craft also carry the destroyed bit.
constexpr unsigned strikeFlag = 0x400000U;
constexpr int parkedRow = -2;

bool isStrikeCraft(const Unit & unit)
{
    constexpr unsigned mask = unit_type_flag::kindMask | unit_type_flag::strikeCraft;
    constexpr unsigned strikeAircraft = unit_type_flag::aircraft | unit_type_flag::strikeCraft;
    return ((unit.unitType->flags & mask) == strikeAircraft) && ((unit.flags & strikeFlag) != 0U);
}

bool restoreParkedPose(const MatchState & match, Unit & unit, int frame, uint32_t altitude)
{
    if (unit.position.y != parkedRow)
    {
        return false;
    }

    // Recalled craft retain their return pose independently of logical facing.
    constexpr int east = 2;
    const bool quick = (match.flags & match_flag::quickBattle) != 0;
    const int returning = board::standing(quick && !defends(match, unit.side) ? board::west : east);

    if ((frame == returning) && (quick || (match.round >= 2)) && (altitude == board::cruiseAltitude))
    {
        unit.recall_frame = frame;
        return true;
    }

    // The off-map cell can put an unused aircraft above cruise altitude.
    constexpr int flightClearance = 32;
    return std::cmp_equal(altitude, std::max(board::cruiseAltitude, unit.flight_floor + flightClearance));
}

bool validFlightLevel(const MatchState & match, const Unit & unit, uint32_t altitude)
{
    if ((altitude == 0U) || ((altitude % board::elevationStep) != 0U))
    {
        return false;
    }

    if ((match.flags & match_flag::quickBattle) != 0)
    {
        return isStrikeCraft(unit) && (altitude <= board::cruiseAltitude);
    }

    return ((match.flags & match_flag::opening) != 0) && (altitude < board::cruiseAltitude);
}

} // namespace

bool canSaveAircraft(const MatchState & match, const Unit & unit, bool regional, int slot)
{
    const bool parked = (unit.flags & unit_flag::destroyed) != 0U;

    if ((match.flags & match_flag::quickBattle) != 0)
    {
        return isStrikeCraft(unit) &&
               (parked ? ((unit.position.x == 0) && (unit.position.y == parkedRow)) : match.battle->sortie == &unit);
    }

    if ((match.flags & match_flag::opening) != 0)
    {
        return true;
    }

    return regional && ((unit.flags & strikeFlag) != 0U) && ((slot == 0) || parked);
}

void writeAircraftPose(Writer & writer, const Unit & unit)
{
    put32(&writer, unit.altitude);
}

bool isParkedAircraft(const MatchState & match, const Unit & unit)
{
    const bool enemyForce = (unit.side != match.owner) && (match.force_count != 0);
    return (((match.flags & match_flag::quickBattle) != 0) || enemyForce) && isStrikeCraft(unit) &&
           ((unit.flags & unit_flag::destroyed) != 0U);
}

bool readAircraftPose(Reader & reader, const MatchState & match, Unit & unit, int frame, bool parked)
{
    const uint32_t altitude = dword(&reader);
    const Cell & cell = *mapCell(&match.map, unit.position.x, unit.position.y);
    unit.flight_floor = binary::masked(cell.feature, board::heightMask);

    const bool valid = parked ? restoreParkedPose(match, unit, frame, altitude) : validFlightLevel(match, unit, altitude);

    if (!valid)
    {
        return false;
    }

    unit.altitude = static_cast<int>(altitude);
    return true;
}

} // namespace save_io
