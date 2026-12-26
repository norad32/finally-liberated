#pragma once

#include "fl/battle/phase.hpp"
#include <cstdint>

struct MatchState;
struct Reader;

namespace save_io
{

struct Writer;

enum class SelectionStatus : uint8_t
{
    Invalid,
    Empty,
    Selected,
};

void writeSelection(Writer & writer, const MatchState & match);

// Resolve the unit before battle preparation, then restore the strike on the new Battle.
[[nodiscard]] SelectionStatus readSelection(Reader & reader, MatchState & match, Phase phase);
[[nodiscard]] bool readStrike(Reader & reader, MatchState & match, SelectionStatus selection);

} // namespace save_io
