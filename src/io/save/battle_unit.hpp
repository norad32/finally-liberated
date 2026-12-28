#pragma once

struct Catalog;
struct Random;
struct Session;
struct Unit;
struct UnitType;

namespace save_io
{

class SaveReader;
struct DetachmentContext;
struct Writer;

[[nodiscard]] bool canSaveUnits(const Session & session, int slot, bool regional);
void writeUnit(Writer & writer, const Unit & unit);
[[nodiscard]] bool readUnit(SaveReader & reader,
                            Session & session,
                            const Catalog & catalog,
                            Random & rng,
                            const UnitType & type,
                            DetachmentContext context,
                            int unitSlot);

} // namespace save_io
