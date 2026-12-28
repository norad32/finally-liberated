#pragma once

#include "fl/io/save/save_game.hpp"
#include <optional>
#include <vector>

struct Catalog;
struct Session;

namespace save_io
{

class LoadLog;

using QuickRosters = decltype(SaveGame::players);

[[nodiscard]] std::optional<std::vector<SavedRegiment>> captureCampaignRosters(const Session & session);
[[nodiscard]] bool captureQuickRosters(const Session & session, QuickRosters & players);
[[nodiscard]] bool restoreQuickRosters(LoadLog & log, const QuickRosters & players, Session & session, const Catalog & catalog);

} // namespace save_io
