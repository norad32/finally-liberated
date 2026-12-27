#pragma once

struct Catalog;
struct Random;
struct Reader;
struct Session;
struct Unit;
struct UnitType;

namespace save_io
{

struct DetachmentContext;
struct Writer;

[[nodiscard]] bool canSaveUnits(const Session & session, int slot, bool regional);
void writeUnit(Writer & writer, const Unit & unit);
[[nodiscard]] bool readUnit(Reader & reader,
                            Session & session,
                            const Catalog & catalog,
                            Random & rng,
                            const UnitType & type,
                            DetachmentContext context,
                            int unitSlot);

} // namespace save_io
