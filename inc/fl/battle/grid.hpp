#pragma once

#include "fl/battle/limits.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace map_limits
{

inline constexpr int routeCapacity = 15000;

} // namespace map_limits

namespace board
{

// The direction of an offset in pixels. North if there is no offset.
[[nodiscard]] int pointDirection(int dx, int dy);

// The same for a shot, which flies south-east if there is no offset.
[[nodiscard]] int shotDirection(int dx, int dy);

} // namespace board

struct Position
{
    int32_t x;
    int32_t y;
    int32_t facing;
};

// Column and row offsets by heading, clockwise from north. Neighbouring columns are half a row apart.
inline constexpr std::array<int, board::directions> step_x = {{0, 1, 2, 1, 0, -1, -2, -1}};
inline constexpr std::array<std::array<int, board::directions>, 2> step_y = {
    {{-1, 0, 0, 1, 1, 1, 0, 0}, {-1, -1, 0, 0, 1, 0, 0, -1}},
};

namespace board
{

// The next tile in a direction. The facing stays the same.
[[nodiscard]] constexpr Position adjacent(Position position, int direction)
{
    const auto odd = static_cast<size_t>(static_cast<unsigned>(position.x) & 1U);
    position.y += step_y.at(odd).at(direction);
    position.x += step_x.at(direction);
    return position;
}

} // namespace board

[[nodiscard]] constexpr bool sameTile(Position left, Position right) noexcept
{
    return (left.x == right.x) && (left.y == right.y);
}

int staggeredDistance(int x, int y, int targetX, int targetY);
[[nodiscard]] inline int staggeredDistance(Position from, Position to)
{
    return staggeredDistance(from.x, from.y, to.x, to.y);
}
int tileDirection(int x, int y, int targetX, int targetY, int fallback);

struct RouteNode
{
    uint8_t priority;
    uint8_t cost;
    uint8_t estimate;
    uint8_t x;
    uint8_t y;
};

struct RouteHeap
{
    int count;
    // The original heap uses one-based slots.
    std::array<RouteNode, map_limits::routeCapacity + 1> nodes;
};

bool pushRoute(RouteHeap * heap, RouteNode node);
bool popRoute(RouteHeap * heap, RouteNode * out);
