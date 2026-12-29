#pragma once

#include "fl/io/save/save_game.hpp"

struct Game;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] std::optional<std::vector<SavedPlayer>> capturePlayers(const Session & session);
[[nodiscard]] bool restorePlayers(LoadLog & log, std::span<const SavedPlayer> players, Game & game);

} // namespace save_io
