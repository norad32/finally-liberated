#pragma once

#include "fl/io/save/save_game.hpp"

struct Battle;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] std::vector<battle_file::LossRecord> captureLosses(const Battle & battle);
// Marks the wrecks on the staged map and leaves out those that have no place there.
void restoreLosses(LoadLog & log, Session & session, std::span<const battle_file::LossRecord> records);

} // namespace save_io
