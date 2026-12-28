#pragma once

#include "fl/io/save/save_game.hpp"
#include <cstdint>
#include <optional>

struct Catalog;
struct Random;
struct Session;

namespace save_io
{

class LoadLog;

// The session determines whether a tactical record follows the forces.
enum class Destination : uint8_t
{
    Battle,
    StrategicMap,
};

// Empty if a part of the campaign can't be saved.
[[nodiscard]] std::optional<SavedCampaign> captureCampaign(const Session & session);
[[nodiscard]] std::optional<Destination>
restoreSession(LoadLog & log, const SaveGame & saved, Session & session, Random & rng, const Catalog & catalog);

} // namespace save_io
