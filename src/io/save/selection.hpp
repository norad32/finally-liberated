#pragma once

#include "fl/battle/phase.hpp"
#include <cstdint>

struct Session;

namespace save_io
{

namespace battle_file
{

struct SelectionRecord;

} // namespace battle_file

struct Writer;

enum class SelectionStatus : uint8_t
{
    Invalid,
    Empty,
    Selected,
};

void writeSelection(Writer & writer, const Session & session);

// Resolve the unit before battle preparation, then restore the strike on the new Battle.
[[nodiscard]] SelectionStatus restoreSelection(Session & session, unsigned selected, Phase phase);
[[nodiscard]] bool restoreStrike(Session & session, const battle_file::SelectionRecord & record, SelectionStatus selection);

} // namespace save_io
