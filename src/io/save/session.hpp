#pragma once

#include "fl/io/save/save_game.hpp"
#include <cstdint>
#include <optional>

struct Catalogue;
struct Random;
struct Session;

namespace save_io
{

class LoadLog;

enum class Destination : uint8_t
{
    Battle,
    StrategicMap,
};

[[nodiscard]] std::optional<SavedCampaign> captureCampaign(const Session & session);
[[nodiscard]] std::optional<Destination>
restoreSession(LoadLog & log, const SaveGame & saved, Session & session, Random & random, const Catalogue & catalogue);

} // namespace save_io
