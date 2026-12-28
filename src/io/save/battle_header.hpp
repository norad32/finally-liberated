#pragma once

#include "fl/battle/phase.hpp"
#include <optional>

struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

// A review of the battle counts as one more round.
inline constexpr int longestBattle = 4096;

// The staged session receives the other values directly. These are needed
// while loading the map and units, before the Battle has been prepared.
struct BattleHeader
{
    Phase phase;
    unsigned fields;
    bool quick;
};

void writeBattleHeader(Writer & writer, const Session & session);
[[nodiscard]] std::optional<BattleHeader> readBattleHeader(SaveReader & reader, Session & session);

} // namespace save_io
