#pragma once

#include "fl/io/save/save_game.hpp"

struct Catalogue;
struct Random;
struct Session;
struct Unit;
struct UnitType;

namespace save_io
{

class LoadLog;
struct DetachmentContext;

[[nodiscard]] bool canSaveUnits(const Session & session, int saveSlotNumber);
[[nodiscard]] SavedUnit captureUnit(const Unit & unit);
[[nodiscard]] bool restoreUnit(LoadLog & log,
                               const SavedUnit & saved,
                               Session & session,
                               const Catalogue & catalogue,
                               Random & random,
                               const UnitType & type,
                               DetachmentContext context,
                               int unitSlot);

} // namespace save_io
