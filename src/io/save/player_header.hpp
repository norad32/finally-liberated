#pragma once

#include "fl/io/save/battle_file.hpp"
#include <optional>

struct Session;
struct Position;

namespace save_io
{

class LoadLog;

struct PlayerHeader
{
    unsigned companies;
    int moraleScore;
    bool quickBattle;
    bool computerControlled;
};

[[nodiscard]] battle_file::PlayerRecord capturePlayerHeader(const Session & session, int armyIndex, Position edge);
[[nodiscard]] std::optional<PlayerHeader>
restorePlayerHeader(LoadLog & log, const battle_file::PlayerRecord & record, Session & session, int armyIndex);

} // namespace save_io
