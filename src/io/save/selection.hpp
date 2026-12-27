#pragma once

#include "fl/battle/phase.hpp"
#include <cstdint>

struct Session;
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

void writeSelection(Writer & writer, const Session & match);

// Resolve the unit before battle preparation, then restore the strike on the new Battle.
[[nodiscard]] SelectionStatus readSelection(Reader & reader, Session & match, Phase phase);
[[nodiscard]] bool readStrike(Reader & reader, Session & match, SelectionStatus selection);

} // namespace save_io
