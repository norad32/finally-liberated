#pragma once

#include "fl/battle/phase.hpp"
#include <optional>

struct MatchState;
struct Reader;
struct Session;

namespace save_io
{

struct Writer;

// The staged session receives the other values directly. These are needed
// while loading the map and units, before the Battle has been prepared.
struct BattleHeader
{
    Phase phase;
    unsigned fields;
    bool quick;
};

void writeBattleHeader(Writer & writer, const MatchState & match);
[[nodiscard]] std::optional<BattleHeader> readBattleHeader(Reader & reader, Session & session, bool shared);
[[nodiscard]] int combatRoundLimit(const MatchState & match, bool regionalAutosave);

} // namespace save_io
