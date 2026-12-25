#pragma once

#include <optional>

struct Catalog;
struct MatchState;
struct Reader;
struct Session;
struct Unit;

namespace save_io
{

struct Writer;

// Pose information needed after the fixed header, while reading the unit extension.
struct UnitHeader
{
    int frame;
    bool parked;
    bool turning;
};

void writeUnitHeader(Writer & writer, const Unit & unit, int frame);
[[nodiscard]] std::optional<UnitHeader>
readUnitHeader(Reader & reader, const Session & session, const Catalog & catalog, Unit & unit, int unitSlot);

[[nodiscard]] bool hasRetainedLeg(const MatchState & match, const Unit & unit);

} // namespace save_io
