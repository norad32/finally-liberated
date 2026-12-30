#include "battle/map/sight.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <utility>

storage::Buffer<uint8_t> createSight(int width, int height)
{
    if ((width < 1) || (height <= map_limits::rowBias))
    {
        return {};
    }

    return storage::Buffer<uint8_t>{static_cast<size_t>(width) * height};
}

namespace
{

constexpr int maxElevation = 7;
constexpr unsigned deflectorShieldBit = 8U;
constexpr unsigned secondaryMask = 31U;
constexpr int maxWeight = std::numeric_limits<uint8_t>::max();

struct Ray
{
    int x;
    int y;
    int up;
    int down;
    int both;
    int rise;
    int fall;
    int error;
};

Ray startRay(int x, int y, int tx, int ty)
{
    const int rise = ((tx + 1) / 2) - ty - (((x + 1) / 2) - y);
    const int fall = (tx / 2) + ty - ((x / 2) + y);
    const int up = rise < 0 ? 5 : 1;
    const int down = fall < 0 ? 7 : 3;
    const int both = (up == 1) && (down == 7) ? 0 : (up + down) / 2;
    return Ray{
        .x = x,
        .y = y,
        .up = up,
        .down = down,
        .both = both,
        .rise = abs(rise),
        .fall = abs(fall),
        .error = abs(rise) - abs(fall),
    };
}

void advance(Ray * r)
{
    const int error = r->error;
    int direction = r->both;

    if (error != 0)
    {
        direction = error > 0 ? r->up : r->down;
    }

    if (error <= 0)
    {
        r->error += 2 * r->rise;
    }

    if (error >= 0)
    {
        r->error -= 2 * r->fall;
    }

    const Position next = board::adjacent({.x = r->x, .y = r->y}, direction);
    r->x = next.x;
    r->y = next.y;
}

int groundHeight(const Tile & tile)
{
    return binary::masked(tile.flags >> 4U, maxElevation);
}

/* Interpolate height at the near edge of the tile. Visibility counts a tied crossing once;
   fields count both axes. */
int heightAt(int from, int to, int step, int span)
{
    const int delta = ((abs(to - from) * ((2 * step) - 1)) + span) / (2 * span);
    return from + (from > to ? -delta : delta);
}

} // namespace

int sightHeight(const Unit & unit)
{
    constexpr int titanHeight = 3;
    return unit.isTitan() ? titanHeight : unit.altitude / board::elevationStep;
}

bool hasLineOfSight(const Map & map, int x, int y, int z, int tx, int ty, int tz)
{
    /* Canonical direction makes reciprocal shots agree on height ties. */
    if ((x > tx) || ((x == tx) && (y > ty)))
    {
        std::swap(x, tx);
        std::swap(y, ty);
        std::swap(z, tz);
    }

    const Tile * from = mapTile(map, x, y);
    const Tile * tile = mapTile(map, tx, ty);

    if ((from == nullptr) || (tile == nullptr))
    {
        return false;
    }

    if (from == tile)
    {
        return true;
    }

    z += groundHeight(*from);
    tz += groundHeight(*tile);
    Ray r = startRay(x, y, tx, ty);
    int span = 0;

    if (z != tz)
    {
        Ray count = r;

        while ((count.x != tx) || (count.y != ty))
        {
            advance(&count);
            span++;
        }
    }

    for (int step = 1;; step++)
    {
        advance(&r);

        if ((r.x == tx) && (r.y == ty))
        {
            return true;
        }

        const Tile * c = mapTile(map, r.x, r.y);
        const int height = (span != 0) ? heightAt(z, tz, step, span) : z;

        if ((c == nullptr) || (groundHeight(*c) + (c->feature >> 4U) > height))
        {
            return false;
        }
    }
}

bool hasLineOfSight(const Map & map, const Unit & from, const Unit & to)
{
    const Position a = from.position;
    const Position b = to.position;
    return hasLineOfSight(map, a.x, a.y, sightHeight(from), b.x, b.y, sightHeight(to));
}

std::optional<TilePosition> traceShotObstruction(const Map & map, Position start, Position end, bool checkDeflectorShields)
{
    const Tile * from = mapTile(map, start.x, start.y);
    const Tile * tile = mapTile(map, end.x, end.y);

    if ((from == nullptr) || (tile == nullptr))
    {
        return std::nullopt;
    }

    Ray r = startRay(start.x, start.y, end.x, end.y);

    if (from == tile)
    {
        if (binary::masked(from->feature, deflectorShieldBit) == 0)
        {
            return std::nullopt;
        }
    }
    else
    {
        const int span = r.rise + r.fall;

        for (int step = 1;; step++)
        {
            advance(&r);
            const Tile * c = mapTile(map, r.x, r.y);
            const int height = heightAt(groundHeight(*from), groundHeight(*tile), step, span);

            if ((c == nullptr) || (groundHeight(*c) + (c->feature >> 4U) > height))
            {
                return std::nullopt;
            }

            if ((checkDeflectorShields ? binary::masked(c->feature, deflectorShieldBit)
                                       : binary::masked(c->secondary, secondaryMask)) != 0)
            {
                break;
            }

            if (c == tile)
            {
                return std::nullopt;
            }
        }
    }

    return TilePosition{.column = r.x, .row = r.y};
}

namespace
{

std::span<uint8_t> sightPlane(const Map & map, uint8_t * linesOfSight)
{
    return {linesOfSight, static_cast<size_t>(map.width) * map.height};
}

void markLineOfSight(const Map & map, uint8_t * linesOfSight, const Ray & ray, int weight)
{
    const int index = tileIndex(map, ray.x, ray.y);
    auto & value = sightPlane(map, linesOfSight).subspan(index).front();

    if (binary::masked(value, board::inLineOfSight) == 0)
    {
        // The original tests bit seven before truncation, even if the
        // sum also carries into the next byte.
        const unsigned sum = value + static_cast<unsigned>(weight);
        value = static_cast<uint8_t>(((sum & board::inLineOfSight) != 0U) ? maxWeight : sum | board::inLineOfSight);
    }
}

struct Shadow
{
    int height{};
    int interval{};
    int change{};
    int elapsed{};

    bool isAboveTerrain()
    {
        if ((interval == 0) || (++elapsed < interval))
        {
            return false;
        }

        height += change;
        elapsed = 0;

        if (height == 0)
        {
            interval = 0;
        }

        return height > maxElevation;
    }

    void project(int top, int origin, int distance)
    {
        if (top > height)
        {
            height = top;
            elapsed = 0;
            interval = top == origin ? 0 : distance / abs(top - origin);
            change = top < origin ? -1 : 1;
        }
    }
};

} // namespace

bool sightRay(const Map & map, int x, int y, int tx, int ty, int weight, int skip, uint8_t * linesOfSight)
{
    const Tile * start = mapTile(map, x, y);

    if (start == nullptr)
    {
        return false;
    }

    tx = std::clamp(tx, 0, map.width - 1);
    ty = std::clamp(ty, -map_limits::rowBias, map.height - map_limits::rowBias - 1);
    Ray r = startRay(x, y, tx, ty);
    const int origin = groundHeight(*start);
    int ground = origin;
    Shadow shadow;

    for (int distance = 1;; distance++)
    {
        if (skip != 0)
        {
            skip--;
        }
        else if (shadow.height <= ground)
        {
            markLineOfSight(map, linesOfSight, r, weight);
        }

        if ((r.x == tx) && (r.y == ty))
        {
            return true;
        }

        advance(&r);
        const Tile * tile = mapTile(map, r.x, r.y);

        if (tile == nullptr)
        {
            return false;
        }

        if (shadow.isAboveTerrain())
        {
            return true;
        }

        ground = groundHeight(*tile);
        shadow.project(ground + (tile->feature >> 4U), origin, distance);
    }
}

int tileSight(const Map & map, int x, int y, int radius, int minimum, uint8_t * linesOfSight)
{
    for (auto & tile : sightPlane(map, linesOfSight))
    {
        tile &= board::inLineOfSight - 1U;
    }

    if ((radius < 0) || (radius > maxWeight) || (minimum < 0) || (minimum > maxWeight))
    {
        return 0;
    }

    int row = y - radius;
    int span = 0;

    // Even a zero radius visits the apex twice and both flanks.
    for (int i = 0; i < std::max(1, radius); i++)
    {
        sightRay(map, x, y, x + span, row, 0, minimum, linesOfSight);
        sightRay(map, x, y, x - span, row, 0, minimum, linesOfSight);
        span += 2;
        row++;
    }

    while (span != 0)
    {
        sightRay(map, x, y, x + span, row, 0, minimum, linesOfSight);
        sightRay(map, x, y, x - span, row, 0, minimum, linesOfSight);
        row++;
        span -= 2;
    }

    sightRay(map, x, y, x, row, 0, minimum, linesOfSight);
    return 4 * (radius - minimum) * (radius + minimum + 1);
}

void updateLinesOfSight(Battlefield & battlefield, Unit & movingUnit)
{
    if (movingUnit.isDestroyed())
    {
        return;
    }

    const unsigned own = binary::bit(movingUnit.armyIndex);
    movingUnit.flags = (movingUnit.flags & ~unit_flag::lineOfSightMask) | own;

    for (Unit & other : battlefield.allUnits())
    {
        if ((other.armyIndex == movingUnit.armyIndex) || !other.isActive())
        {
            continue;
        }

        if (!(battlefield.battle && battlefield.battle->cheats.eyeOfTerror) &&
            !hasLineOfSight(battlefield.map, movingUnit, other))
        {
            continue;
        }

        const bool found = (other.flags & own) == 0U;
        other.flags |= own;
        movingUnit.flags |= binary::bit(other.armyIndex);

        if (found && movingUnit.undo.valid)
        {
            movingUnit.undo = movingUnit.undoPoint();
        }
    }
}

void clearLinesOfSight(Battlefield & battlefield, unsigned armies)
{
    for (Unit & unit : battlefield.allUnits())
    {
        const unsigned owner = binary::bit(unit.armyIndex);

        if ((armies & owner) != 0U)
        {
            unit.flags = (unit.flags & ~unit_flag::lineOfSightMask) | owner;
        }
    }
}
