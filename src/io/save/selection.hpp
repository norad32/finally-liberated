#pragma once

#include "fl/battle/phase.hpp"
#include "fl/io/save/save_game.hpp"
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

// Resolve the unit before battle preparation, then restore the strike on the new Battle.
[[nodiscard]] SelectionStatus restoreSelection(LoadLog & log, Session & session, unsigned selected, Phase phase);
// An aircraft in the air is always the selected unit.
[[nodiscard]] SelectionStatus
restoreStrike(LoadLog & log, Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection);

} // namespace save_io
