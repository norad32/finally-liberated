#pragma once

#include "fl/io/save/save_game.hpp"

struct Battle;
struct Reader;
struct Session;

namespace save_io
{

[[nodiscard]] std::vector<battle_file::LossRecord> captureLosses(const Battle & battle);
// The final list consumes the rest of the slot and marks wrecks on the staged map.
[[nodiscard]] bool restoreLosses(Session * session, std::span<const battle_file::LossRecord> records);

} // namespace save_io
