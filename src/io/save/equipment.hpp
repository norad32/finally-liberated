#pragma once

struct Catalog;
struct Reader;
struct Unit;

namespace save_io
{

struct Writer;

void writeEquipment(Writer & writer, const Unit & unit);

// Overlay the saved state on the mounts and capacity initialized by equipUnit.
[[nodiscard]] bool readEquipment(Reader & reader, Unit & unit, const Catalog & catalog);

} // namespace save_io
