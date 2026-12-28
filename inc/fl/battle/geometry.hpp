#pragma once

#include "fl/battle/grid.hpp"

struct Map;

struct Pixel
{
    int x{};
    int y{};
};

struct TilePosition
{
    int column{};
    int row{};
};

namespace combat
{

[[nodiscard]] Pixel project(int direction, Pixel offset);
[[nodiscard]] Position clampToMap(const Map & map, Position position);
[[nodiscard]] Pixel tilePoint(const Map & map, Position position);
[[nodiscard]] int longestSide(Pixel from, Pixel to);
[[nodiscard]] Pixel extendRay(const Map & map, Pixel from, Pixel to);

} // namespace combat
