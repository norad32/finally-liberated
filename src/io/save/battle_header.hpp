#pragma once

#include "fl/battle/phase.hpp"
#include "fl/io/save/save_game.hpp"
#include <optional>

struct Session;

namespace save_io
{

class LoadLog;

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

[[nodiscard]] battle_file::BattleRecord captureBattleHeader(const Session & session);
[[nodiscard]] std::optional<BattleHeader> restoreBattleHeader(const battle_file::BattleRecord & record, Session & session);

} // namespace save_io
