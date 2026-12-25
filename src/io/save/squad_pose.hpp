#pragma once

struct Reader;
struct Unit;

namespace save_io
{

struct Writer;

void writeSquadPose(Writer & writer, const Unit & unit);

// Overlay the saved pose after makeSquad has rolled the members' sprites.
[[nodiscard]] bool readSquadPose(Reader & reader, Unit & unit, int size);

} // namespace save_io
