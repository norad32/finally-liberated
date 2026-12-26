#pragma once

struct Reader;
struct Unit;
struct UnitView;

namespace save_io
{

struct Writer;

void writeSquadPose(Writer & writer, const Unit & unit, const UnitView & unitView);

// Overlay the saved pose after makeSquad has rolled the members' sprites.
[[nodiscard]] bool readSquadPose(Reader & reader, Unit & unit, UnitView & unitView, int size);

} // namespace save_io
