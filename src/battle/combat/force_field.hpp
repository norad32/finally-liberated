#pragma once

#include "fl/battle/grid.hpp"

struct Map;
struct Battlefield;

namespace combat
{

[[nodiscard]] bool coveredByForceField(const Map & map, Position position);

// The Dragster whose field deflects a shot here. The search misses four tiles beside it, and
// then returns the fallback.
[[nodiscard]] int forceFieldSource(const Battlefield & battlefield, Position position, int fallback);

} // namespace combat
