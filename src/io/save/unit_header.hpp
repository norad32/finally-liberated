#pragma once

#include "fl/io/save/save_game.hpp"
#include <optional>

struct Catalog;
struct Session;
struct Unit;

namespace save_io
{

class LoadLog;

// Pose information needed after the fixed header, while reading the unit extension.
struct UnitHeader
{
    int frame;
    bool parked;
};

[[nodiscard]] battle_file::UnitRecord captureUnitHeader(const Unit & unit, int frame);
[[nodiscard]] std::optional<UnitHeader> restoreUnitHeader(LoadLog & log,
                                                          const battle_file::UnitRecord & record,
                                                          const Session & session,
                                                          const Catalog & catalog,
                                                          Unit & unit,
                                                          int unitSlot);

[[nodiscard]] bool hasRetainedLeg(const Session & session, const Unit & unit);

} // namespace save_io
