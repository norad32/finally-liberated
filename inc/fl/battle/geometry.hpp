#pragma once

#include "fl/battle/grid.hpp"

struct Map;

// A place on the map, or a distance, in pixels.
struct Pixel
{
    int x{};
    int y{};
};

struct Tile
{
    int column{};
    int row{};
};

namespace combat
{

[[nodiscard]] Pixel project(int direction, Pixel offset);
[[nodiscard]] Position clampToMap(const Map & map, Position position);
// The only way from a tile to pixels.
[[nodiscard]] Pixel tilePoint(const Map & map, Position position);
[[nodiscard]] int longestSide(Pixel from, Pixel to);
[[nodiscard]] Pixel extendRay(const Map & map, Pixel from, Pixel to);

} // namespace combat
