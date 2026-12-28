#pragma once

#include "fl/io/save/save_game.hpp"
#include <optional>
#include <vector>

struct Catalogue;
struct Session;

namespace save_io
{

class LoadLog;

using QuickBattleRosters = decltype(SaveGame::players);

[[nodiscard]] std::optional<std::vector<SavedRegiment>> captureCampaignRosters(const Session & session);
[[nodiscard]] bool captureQuickBattleRosters(const Session & session, QuickBattleRosters & players);
[[nodiscard]] bool
restoreQuickBattleRosters(LoadLog & log, const QuickBattleRosters & players, Session & session, const Catalogue & catalogue);

} // namespace save_io
