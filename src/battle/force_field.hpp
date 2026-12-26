#pragma once

#include "fl/battle/grid.hpp"

struct Map;
struct Session;

namespace combat
{

[[nodiscard]] bool coveredByField(const Map * map, Position position);
[[nodiscard]] int fieldSource(const Session * session, Position position);

} // namespace combat
