#pragma once

#include "fl/io/save/battle_file.hpp"
#include <span>
#include <vector>

struct Battle;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] std::vector<battle_file::LossRecord> captureLosses(const Battle & battle);
void restoreLosses(LoadLog & log, Session & session, std::span<const battle_file::LossRecord> records);

} // namespace save_io
