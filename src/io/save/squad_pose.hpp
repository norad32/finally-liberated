#pragma once

#include "fl/io/save/battle_file.hpp"

struct Unit;

namespace save_io
{

class LoadLog;

[[nodiscard]] battle_file::SquadRecord captureSquadPose(const Unit & unit);

// Overlay the saved pose after makeSquad has rolled the squad members' sprites.
void restoreSquadPose(LoadLog & log, const battle_file::SquadRecord & record, Unit & unit, int size);

} // namespace save_io
