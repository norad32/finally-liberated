#pragma once

#include <cstdint>

struct Catalog;
struct DetachmentCard;
struct Session;
struct PlayerRoster;
struct Regiment;

namespace save_io
{

struct Writer;

enum class RosterKind : uint8_t
{
    Preset,
    QuickBattle,
    Campaign,
};

void writeRosterDetachment(Writer & writer,
                           const PlayerRoster & roster,
                           const DetachmentCard & card,
                           int index,
                           RosterKind kind);
[[nodiscard]] bool restoreQuickDetachments(Session & session, const Catalog & catalog, const Regiment & army, int side);

} // namespace save_io
