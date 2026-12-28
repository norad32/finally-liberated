#pragma once

struct Session;
struct Reader;
struct Unit;

namespace save_io
{

struct Writer;

[[nodiscard]] bool canSaveAircraft(const Session & session, const Unit & unit, bool regional, int slot);
void writeAircraftPose(Writer & writer, const Unit & unit);

// Parked aircraft use an off-map cell. Validate the location before reading the altitude.
[[nodiscard]] bool isParkedAircraft(const Session & session, const Unit & unit);
[[nodiscard]] bool readAircraftPose(Reader & reader, const Session & session, Unit & unit, int frame, bool parked);

} // namespace save_io
