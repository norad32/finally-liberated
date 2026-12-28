#pragma once

#include "fl/io/save/save_game.hpp"
#include <optional>

struct Session;
struct Position;

namespace save_io
{

class LoadLog;

// The score can only be checked and published after loading the companies.
struct PlayerHeader
{
    unsigned companies;
    int points;
    bool quick;
    bool ai;
};

[[nodiscard]] battle_file::PlayerRecord capturePlayerHeader(const Session & session, int side, Position edge);
[[nodiscard]] std::optional<PlayerHeader>
restorePlayerHeader(LoadLog & log, const battle_file::PlayerRecord & record, Session & session, int side);

} // namespace save_io
