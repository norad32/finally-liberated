#pragma once

#include "fl/io/save/battle_file.hpp"
#include <optional>

struct Catalogue;
struct Session;
struct Unit;

namespace save_io
{

class LoadLog;

struct UnitHeader
{
    int frame;
    bool parked;
};

[[nodiscard]] battle_file::UnitRecord captureUnitHeader(const Unit & unit, int frame);
[[nodiscard]] std::optional<UnitHeader> restoreUnitHeader(LoadLog & log,
                                                          const battle_file::UnitRecord & record,
                                                          const Session & session,
                                                          const Catalogue & catalogue,
                                                          Unit & unit,
                                                          int unitSlot);

[[nodiscard]] bool hasRetainedLeg(const Session & session, const Unit & unit);

} // namespace save_io
