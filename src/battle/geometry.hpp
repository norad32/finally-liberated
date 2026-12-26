#pragma once

#include "fl/battle/grid.hpp"

struct Map;

namespace combat
{

struct Point
{
    int x{};
    int y{};
};

[[nodiscard]] Position adjacent(Position position, int direction);
[[nodiscard]] Point project(int direction, Point offset);
[[nodiscard]] Position clampToMap(const Map & map, Position position);
[[nodiscard]] Point tilePoint(const Map & map, Position position);
[[nodiscard]] int longestSide(Point from, Point to);
[[nodiscard]] Point extendRay(const Map & map, Point from, Point to);

} // namespace combat
