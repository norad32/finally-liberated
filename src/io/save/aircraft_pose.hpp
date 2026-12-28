#pragma once

#include "fl/io/save/save_game.hpp"

struct Session;
struct Unit;

namespace save_io
{

class LoadLog;

[[nodiscard]] bool canSaveAircraft(const Session & session, const Unit & unit, int slot);
[[nodiscard]] battle_file::AircraftRecord captureAircraftPose(const Unit & unit);

// Parked aircraft use an off-map cell. Validate the location before reading the altitude.
[[nodiscard]] bool isParkedAircraft(const Session & session, const Unit & unit);
// Takes an aircraft off the map until it is called.
void parkAircraft(const Session & session, Unit & unit);
[[nodiscard]] bool restoreAircraftPose(LoadLog & log,
                                       const battle_file::AircraftRecord & record,
                                       const Session & session,
                                       Unit & unit,
                                       int frame,
                                       bool parked);

} // namespace save_io
