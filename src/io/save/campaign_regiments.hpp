#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] bool
restoreCampaignRegiments(LoadLog & log, const SavedCampaign & saved, Session & session, const Catalogue & catalogue);

} // namespace save_io
