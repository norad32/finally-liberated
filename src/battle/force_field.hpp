#pragma once

#include "fl/battle/grid.hpp"

struct Map;
struct Session;

namespace combat
{

[[nodiscard]] bool coveredByField(const Map * map, Position position);

// The Dragster whose field deflects a shot here. The search misses four tiles beside it, and
// then returns the fallback.
[[nodiscard]] int fieldSource(const Session * session, Position position, int fallback);

} // namespace combat
