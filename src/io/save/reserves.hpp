#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] bool captureReserves(const Session & session, SavedCampaign & saved);
[[nodiscard]] bool restoreReserves(const SavedCampaign & saved, Session & session, const Catalogue & catalogue);

} // namespace save_io
