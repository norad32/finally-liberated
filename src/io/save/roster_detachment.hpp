#pragma once

#include "fl/io/save/roster_file.hpp"
#include <cstdint>

struct Catalogue;
struct DetachmentCard;
struct Session;
struct RegimentRoster;
struct Regiment;

namespace save_io
{

class LoadLog;

enum class RosterKind : uint8_t
{
    Preset,
    QuickBattle,
    Campaign,
};

[[nodiscard]] roster_file::DetachmentRecord
captureRosterDetachment(const RegimentRoster & roster, const DetachmentCard & card, int index, RosterKind kind);
[[nodiscard]] bool restoreQuickBattleDetachments(LoadLog & log,
                                                 Session & session,
                                                 const Catalogue & catalogue,
                                                 const Regiment & army,
                                                 int armyIndex);

} // namespace save_io
