#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalog;
struct Unit;

namespace save_io
{

class LoadLog;

[[nodiscard]] battle_file::EquipmentRecord captureEquipment(const Unit & unit);
[[nodiscard]] battle_file::TitanRecord captureTitan(const Unit & unit);

// Overlay the saved state on the mounts and capacity initialized by equipUnit.
[[nodiscard]] bool restoreEquipment(LoadLog & log, const SavedUnit & saved, Unit & unit, const Catalog & catalog);

} // namespace save_io
