#include "fl/battle/grid.hpp"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace
{

[[nodiscard]] int parity(int column)
{
    return static_cast<int>(static_cast<unsigned>(column) & 1U);
}

[[nodiscard]] bool isEarlier(RouteNode left, RouteNode right)
{
    // Equal estimates prefer the path that has already travelled farther.
    return (left.priority < right.priority) || ((left.priority == right.priority) && (left.cost > right.cost));
}

int compassDirection(int horizontal, int vertical, bool west, bool north)
{
    enum class Direction : uint8_t
    {
        North,
        NorthEast,
        East,
        SouthEast,
        South,
        SouthWest,
        West,
        NorthWest,
    };

    if (vertical > (2 * horizontal))
    {
        return std::to_underlying(north ? Direction::North : Direction::South);
    }

    if (horizontal > (2 * vertical))
    {
        return std::to_underlying(west ? Direction::West : Direction::East);
    }

    if (north)
    {
        return std::to_underlying(west ? Direction::NorthWest : Direction::NorthEast);
    }

    return std::to_underlying(west ? Direction::SouthWest : Direction::SouthEast);
}

} // namespace

int staggeredDistance(int x, int y, int targetX, int targetY)
{
    // Odd columns sit half a row above their even neighbors.
    const int vertical = (2 * (targetY - y)) + parity(x) - parity(targetX);
    return (abs(targetX - x) + abs(vertical)) / 2;
}

int board::pointDirection(int dx, int dy)
{
    // Halving first makes a one-pixel horizontal offset count as no motion.
    return ((abs(dx) / 2 == 0) && (dy == 0)) ? 0 : shotDirection(dx, dy);
}

int board::shotDirection(int dx, int dy)
{
    return compassDirection(abs(dx) / 2, abs(dy), dx < 0, dy < 0);
}

int tileDirection(int x, int y, int targetX, int targetY, int fallback)
{
    int horizontal = abs(targetX - x);
    int vertical = 2 * abs(targetY - y);

    if ((horizontal == 0) && (vertical == 0))
    {
        return fallback;
    }

    if (parity(horizontal) != 0)
    {
        if ((parity(targetX) != 0) ? (targetY <= y) : (targetY >= y))
        {
            vertical++;
        }

        horizontal++;
    }

    const bool north = (targetY < y) || ((targetY == y) && (parity(x) == 0));
    return compassDirection(horizontal, vertical, targetX < x, north);
}

bool pushRoute(RouteHeap * heap, RouteNode node)
{
    if (heap->count == map_limits::routeCapacity)
    {
        return false;
    }

    heap->count++;
    auto slot = static_cast<size_t>(heap->count);

    while ((slot > 1) && isEarlier(node, heap->nodes.at(slot / 2)))
    {
        heap->nodes.at(slot) = heap->nodes.at(slot / 2);
        slot /= 2;
    }

    heap->nodes.at(slot) = node;
    return true;
}

bool popRoute(RouteHeap * heap, RouteNode * out)
{
    if (heap->count == 0)
    {
        return false;
    }

    *out = heap->nodes.at(1);
    const RouteNode last = heap->nodes.at(static_cast<size_t>(heap->count));
    heap->count--;
    const auto count = static_cast<size_t>(heap->count);
    size_t slot = 1;

    while ((slot * 2) <= count)
    {
        size_t child = slot * 2;

        if ((child < count) && isEarlier(heap->nodes.at(child + 1), heap->nodes.at(child)))
        {
            child++;
        }

        if (!isEarlier(heap->nodes.at(child), last))
        {
            break;
        }

        heap->nodes.at(slot) = heap->nodes.at(child);
        slot = child;
    }

    heap->nodes.at(slot) = last;
    return true;
}
