#pragma once

struct Catalog;
struct Unit;

namespace save_io
{

class SaveReader;
struct Writer;

void writeEquipment(Writer & writer, const Unit & unit);

// Overlay the saved state on the mounts and capacity initialized by equipUnit.
[[nodiscard]] bool readEquipment(SaveReader & reader, Unit & unit, const Catalog & catalog);

} // namespace save_io
