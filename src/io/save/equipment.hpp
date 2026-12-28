#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct Unit;

namespace save_io
{

class LoadLog;

[[nodiscard]] battle_file::EquipmentRecord captureEquipment(const Unit & unit);
[[nodiscard]] battle_file::TitanRecord captureTitan(const Unit & unit);

[[nodiscard]] bool restoreEquipment(LoadLog & log, const SavedUnit & saved, Unit & unit, const Catalogue & catalogue);

} // namespace save_io
