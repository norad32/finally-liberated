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

void writeSelection(Writer & writer, const Session & session);

// Resolve the unit before battle preparation, then restore the strike on the new Battle.
[[nodiscard]] SelectionStatus readSelection(Reader & reader, Session & session, Phase phase);
[[nodiscard]] bool readStrike(Reader & reader, Session & session, SelectionStatus selection);

} // namespace save_io
