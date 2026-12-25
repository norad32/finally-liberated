#pragma once

#include <array>
#include <cstdint>

namespace map_limits
{

inline constexpr int routeCapacity = 15000;

} // namespace map_limits

namespace board
{

[[nodiscard]] int pointDirection(int dx, int dy);

} // namespace board

struct Position
{
    int32_t x;
    int32_t y;
    int32_t facing;
};

int staggeredDistance(int x, int y, int tx, int ty);
int tileDirection(int x, int y, int tx, int ty, int fallback);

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
