#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct Random;
struct Session;

namespace save_io
{

class LoadLog;

inline constexpr uint32_t regionVersion = 0x410;

[[nodiscard]] std::optional<std::vector<SavedRegion>> captureCampaignRegions(const Session & session);
[[nodiscard]] bool restoreRegions(const SavedCampaign & saved, Session & session, Random & random, const Catalogue & catalogue);
[[nodiscard]] bool restoreCampaignRegions(LoadLog & log,
                                          const SavedCampaign & saved,
                                          Session & session,
                                          Random & random,
                                          const Catalogue & catalogue);

} // namespace save_io
