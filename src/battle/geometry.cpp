#include "battle/geometry.hpp"
#include "fl/battle.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstdlib>

namespace
{

bool isSlope(const Cell & cell)
{
    const int tile = cell.flags >> 7U;
    return (tile != 0) && (tile < board::firstFlatTile);
}

} // namespace

int groundY(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    int y = (position.y * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::halfTile : 0) -
            binary::masked(cell->flags, board::elevationMask);

    if (isSlope(*cell) && (map->sets.at(binary::masked(cell->flags, board::setMask)).kind != 0))
    {
        y -= board::quarterTile;
    }

    return y;
}

int screenY(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (position.y * board::tilePixels) + ((binary::parity(position.x) == 0) ? board::elevationStep : 0) -
           binary::masked(cell->flags, board::elevationMask) - (isSlope(*cell) ? board::quarterTile : 0);
}

Position combat::adjacent(Position position, int direction)
{
    position.y += step_y.at(binary::parity(position.x)).at(direction);
    position.x += step_x.at(direction);
    return position;
}

Position combat::clampToMap(const Map & map, Position position)
{
    position.x = std::clamp(position.x, 0, map.width - 1);
    position.y = std::clamp(position.y, -map_limits::rowBias, map.height - map_limits::rowBias - 1);
    return position;
}

combat::Point combat::tilePoint(const Map & map, Position position)
{
    return {.x = position.x * board::tilePixels, .y = screenY(&map, position)};
}

int combat::longestSide(Point from, Point to)
{
    return std::max(abs(to.x - from.x), abs(to.y - from.y));
}

/* Mount and armour offsets share the same projection, including the
   separate truncations on diagonal bearings. */
combat::Point combat::project(int direction, Point offset)
{
    constexpr int southWest = board::west - 1;
    const auto [x, y] = offset;

    switch (direction)
    {
        case 0:
            return offset;

        case 1:
            return {.x = (x / 2) - y, .y = (y * 2 / 3) + (x / 4)};

        case 2:
            return {.x = -2 * y, .y = x / 2};

        case 3:
            return {.x = -y - (x / 2), .y = (-y * 2 / 3) + (x / 4)};

        case 4:
            return {.x = -x, .y = -y};

        case southWest:
            return {.x = y - (x / 2), .y = (-y * 2 / 3) - (x / 4)};

        case board::west:
            return {.x = 2 * y, .y = -x / 2};

        default:
            return {.x = y + (x / 2), .y = (y * 2 / 3) - (x / 4)};
    }
}

/* A missed round continues beyond the target. Truncate the intercept before testing the
   edges in left/top/right/bottom order. */
combat::Point combat::extendRay(const Map & map, Point from, Point to)
{
    const int dx = to.x - from.x;
    const int dy = to.y - from.y;
    const int right = (map.width * board::tilePixels) - 1;
    const int bottom = ((map.height - (2 * map_limits::rowBias)) * board::tilePixels) - 1;

    if (dx == 0)
    {
        return {.x = to.x, .y = dy > 0 ? bottom : 0};
    }

    if (dy == 0)
    {
        return {.x = dx > 0 ? right : 0, .y = to.y};
    }

    const int intercept = from.y - (dy * from.x / dx);
    const int topX = -intercept * dx / dy;
    const int rightY = (dy * right / dx) + intercept;
    const int bottomX = (bottom - intercept) * dx / dy;

    if ((dx < 0) && (intercept >= 0) && (intercept <= bottom))
    {
        return {.x = 0, .y = intercept};
    }

    if ((dy < 0) && (topX >= 0) && (topX <= right))
    {
        return {.x = topX, .y = 0};
    }

    if ((dx > 0) && (rightY >= 0) && (rightY <= bottom))
    {
        return {.x = right, .y = rightY};
    }

    if ((dy > 0) && (bottomX >= 0) && (bottomX <= right))
    {
        return {.x = bottomX, .y = bottom};
    }

    return to;
}
