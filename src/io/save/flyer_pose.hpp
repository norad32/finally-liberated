#pragma once

#include "fl/io/save/battle_file.hpp"

struct Session;
struct Unit;

namespace save_io
{

class LoadLog;

[[nodiscard]] bool canSaveFlyer(const Session & session, const Unit & unit, int saveSlotNumber);
[[nodiscard]] battle_file::FlyerRecord captureFlyerPose(const Unit & unit);

// Parked flyers use an off-map tile. Validate the location before reading the altitude.
[[nodiscard]] bool isParkedFlyer(const Session & session, const Unit & unit);
void parkFlyer(const Session & session, Unit & unit);
[[nodiscard]] bool restoreFlyerPose(LoadLog & log,
                                    const battle_file::FlyerRecord & record,
                                    const Session & session,
                                    Unit & unit,
                                    int frame,
                                    bool parked);

} // namespace save_io
