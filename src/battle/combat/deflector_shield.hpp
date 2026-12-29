#pragma once

#include "fl/battle/grid.hpp"

struct Map;
struct Battlefield;

namespace combat
{

[[nodiscard]] bool coveredByDeflectorShield(const Map & map, Position position);

// The Dragster whose shield deflects a shot here. The search misses four tiles beside it, and
// then returns the fallback.
[[nodiscard]] int deflectorShieldSource(const Battlefield & battlefield, Position position, int fallback);

} // namespace combat
