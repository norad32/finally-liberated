#pragma once

struct MatchState;
struct Reader;
struct Unit;

namespace save_io
{

struct Writer;

[[nodiscard]] bool canSaveAircraft(const MatchState & match, const Unit & unit, bool regional, int slot);
void writeAircraftPose(Writer & writer, const Unit & unit);

// Parked aircraft use an off-map cell. Validate the location before reading the altitude.
[[nodiscard]] bool isParkedAircraft(const MatchState & match, const Unit & unit);
[[nodiscard]] bool readAircraftPose(Reader & reader, const MatchState & match, Unit & unit, int frame, bool parked);

} // namespace save_io
