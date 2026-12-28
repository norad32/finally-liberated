#pragma once

#include "fl/io/save/save_game.hpp"

struct Reader;
struct Unit;

namespace save_io
{

[[nodiscard]] battle_file::SquadRecord captureSquadPose(const Unit & unit);

// Overlay the saved pose after makeSquad has rolled the members' sprites.
[[nodiscard]] bool restoreSquadPose(const battle_file::SquadRecord & record, Unit & unit, int size);

} // namespace save_io
