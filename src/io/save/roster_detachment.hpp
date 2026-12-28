#pragma once

#include "fl/io/save/save_game.hpp"
#include <cstdint>

struct Catalog;
struct DetachmentCard;
struct Session;
struct PlayerRoster;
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
captureRosterDetachment(const PlayerRoster & roster, const DetachmentCard & card, int index, RosterKind kind);
[[nodiscard]] bool
restoreQuickDetachments(LoadLog & log, Session & session, const Catalog & catalog, const Regiment & army, int armyIndex);

} // namespace save_io
