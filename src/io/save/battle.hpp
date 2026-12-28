#pragma once

#include "fl/io/save.hpp"
#include "fl/io/save/save_game.hpp"
#include <expected>

struct Game;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] std::expected<void, SaveError> canSaveBattle(const Session & session, int slot);
// Empty if a part of the battle can't be saved.
[[nodiscard]] std::optional<SavedBattle> captureBattle(const Session & session);
[[nodiscard]] bool restoreBattle(LoadLog & log, const SavedBattle & saved, Game & game);

} // namespace save_io
