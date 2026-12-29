#pragma once

#include "fl/io/save/save_game.hpp"

struct Session;
struct Reader;
struct Region;

namespace save_io
{

class LoadLog;

[[nodiscard]] std::vector<battle_file::ObjectiveRecord> captureObjectives(const Session & session, const Region & region);
[[nodiscard]] bool restoreObjectives(LoadLog & log,
                                     std::span<const battle_file::ObjectiveRecord> records,
                                     Session & session,
                                     Region & region,
                                     bool quickBattle);

} // namespace save_io
