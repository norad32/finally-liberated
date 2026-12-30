#pragma once

#include "fl/battle/battle_activity.hpp"
#include "fl/io/save/battle_file.hpp"
#include <optional>

struct Session;

namespace save_io
{

class LoadLog;

inline constexpr int longestBattle = 4096;

struct BattleHeader
{
    BattleActivity activity;
    bool quickBattle;
};

[[nodiscard]] battle_file::BattleRecord captureBattleHeader(const Session & session);
[[nodiscard]] std::optional<BattleHeader>
restoreBattleHeader(LoadLog & log, const battle_file::BattleRecord & record, Session & session);

} // namespace save_io
