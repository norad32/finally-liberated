#pragma once

#include <optional>

struct Catalog;
struct Session;
struct Session;
struct Unit;

namespace save_io
{

class SaveReader;
struct Writer;

// Pose information needed after the fixed header, while reading the unit extension.
struct UnitHeader
{
    int frame;
    bool parked;
};

void writeUnitHeader(Writer & writer, const Unit & unit, int frame);
[[nodiscard]] std::optional<UnitHeader>
readUnitHeader(SaveReader & reader, const Session & session, const Catalog & catalog, Unit & unit, int unitSlot);

[[nodiscard]] bool hasRetainedLeg(const Session & session, const Unit & unit);

} // namespace save_io
