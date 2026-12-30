#pragma once

#include "fl/battle/battle_activity.hpp"
#include "fl/io/save/battle_file.hpp"
#include <cstdint>

struct Session;

namespace save_io
{

class LoadLog;

enum class SelectionStatus : uint8_t
{
    Invalid,
    Empty,
    Selected,
};

[[nodiscard]] battle_file::SelectionRecord captureSelection(const Session & session);

// Resolve the unit before battle preparation, then restore the air strike on the new Battle.
[[nodiscard]] SelectionStatus restoreSelection(LoadLog & log, Session & session, unsigned selected, BattleActivity activity);
[[nodiscard]] SelectionStatus
restoreAirStrike(LoadLog & log, Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection);

} // namespace save_io
