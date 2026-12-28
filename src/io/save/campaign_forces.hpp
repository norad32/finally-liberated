#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalog;
struct Session;

namespace save_io
{

class LoadLog;

[[nodiscard]] bool
restoreCampaignForces(LoadLog & log, const SavedCampaign & saved, Session & session, const Catalog & catalog);

} // namespace save_io
