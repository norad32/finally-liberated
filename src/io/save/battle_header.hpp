#pragma once

#include "fl/battle/phase.hpp"
#include <optional>

struct Session;
struct Session;

namespace save_io
{

class SaveReader;
struct Writer;

// The staged session receives the other values directly. These are needed
// while loading the map and units, before the Battle has been prepared.
struct BattleHeader
{
    Phase phase;
    unsigned fields;
    bool quick;
};

void writeBattleHeader(Writer & writer, const Session & session);
[[nodiscard]] std::optional<BattleHeader> readBattleHeader(SaveReader & reader, Session & session, bool shared);
[[nodiscard]] int combatRoundLimit(const Session & session, bool regionalAutosave);

} // namespace save_io
