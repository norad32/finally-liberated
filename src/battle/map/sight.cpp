#include "battle/map/sight.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <span>

namespace
{

constexpr int maxElevation = 7;
constexpr unsigned fieldBit = 8U;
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
    int dir = r->both;

    if (error != 0)
    {
        dir = error > 0 ? r->up : r->down;
    }

    if (error <= 0)
    {
        r->error += 2 * r->rise;
    }

    if (error >= 0)
    {
        r->error -= 2 * r->fall;
    }

    const Position next = board::adjacent({.x = r->x, .y = r->y}, dir);
    r->x = next.x;
    r->y = next.y;
}

int groundHeight(const Cell & cell)
{
    return binary::masked(cell.flags >> 4U, maxElevation);
}

/* Interpolate height at the near edge of the cell. Visibility counts a tied crossing once;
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

    const Cell * from = mapCell(map, x, y);
    const Cell * cell = mapCell(map, tx, ty);

    if ((from == nullptr) || (cell == nullptr))
    {
        return false;
    }

    if (from == cell)
    {
        return true;
    }

    z += groundHeight(*from);
    tz += groundHeight(*cell);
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

        const Cell * c = mapCell(map, r.x, r.y);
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

std::optional<Tile> traceField(const Map & map, Position start, Position end, bool field)
{
    const Cell * from = mapCell(map, start.x, start.y);
    const Cell * cell = mapCell(map, end.x, end.y);

    if ((from == nullptr) || (cell == nullptr))
    {
        return std::nullopt;
    }

    Ray r = startRay(start.x, start.y, end.x, end.y);

    if (from == cell)
    {
        if (binary::masked(from->feature, fieldBit) == 0)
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
            const Cell * c = mapCell(map, r.x, r.y);
            const int height = heightAt(groundHeight(*from), groundHeight(*cell), step, span);

            if ((c == nullptr) || (groundHeight(*c) + (c->feature >> 4U) > height))
            {
                return std::nullopt;
            }

            if ((field ? binary::masked(c->feature, fieldBit) : binary::masked(c->secondary, secondaryMask)) != 0)
            {
                break;
            }

            if (c == cell)
            {
                return std::nullopt;
            }
        }
    }

    return Tile{.column = r.x, .row = r.y};
}

namespace
{

std::span<uint8_t> sightPlane(const Map & map, uint8_t * linesOfSight)
{
    return {linesOfSight, static_cast<size_t>(map.width) * map.height};
}

void markLineOfSight(const Map & map, uint8_t * linesOfSight, const Ray & ray, int weight)
{
    const int index = cellIndex(map, ray.x, ray.y);
    auto & value = sightPlane(map, linesOfSight).subspan(index).front();

    if (binary::masked(value, board::inLineOfSight) == 0)
    {
        // The original tests bit seven before truncation, even if the
        // sum also carries into the next byte.
        const unsigned sum = value + static_cast<unsigned>(weight);
        value = static_cast<uint8_t>(((sum & board::inLineOfSight) != 0U) ? maxWeight : sum | board::inLineOfSight);
    }
}

// The slope changes only at a newly exposed obstruction.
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
    const Cell * start = mapCell(map, x, y);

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
        const Cell * cell = mapCell(map, r.x, r.y);

        if (cell == nullptr)
        {
            return false;
        }

        if (shadow.isAboveTerrain())
        {
            return true;
        }

        ground = groundHeight(*cell);
        shadow.project(ground + (cell->feature >> 4U), origin, distance);
    }
}

int tileSight(const Map & map, int x, int y, int radius, int minimum, uint8_t * linesOfSight)
{
    for (auto & cell : sightPlane(map, linesOfSight))
    {
        cell &= board::inLineOfSight - 1U;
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

    const unsigned own = binary::bit(movingUnit.side);
    movingUnit.flags = (movingUnit.flags & ~unit_flag::lineOfSightMask) | own;

    for (Unit & other : battlefield.allUnits())
    {
        if ((other.side == movingUnit.side) || !other.isActive())
        {
            continue;
        }

        if (!hasLineOfSight(battlefield.map, movingUnit, other))
        {
            continue;
        }

        other.flags |= own;
        movingUnit.flags |= binary::bit(other.side);
    }
}

/* The overlay tests direct visibility at maximum range, even for indirect weapons with a
   minimum. Both sweeps include the center column. */
int plotRange(Map & map, const Unit & unit, int * bank)
{
    const WeaponProfile profile = weaponProfile(unit, *bank);
    *bank = profile.bank;
    const int x = unit.position.x;
    const int y = unit.position.y;
    int first = y - profile.maximum;
    int last = y + profile.maximum;
    int queries = 0;

    for (int i = 0; i < map.width * map.height; i++)
    {
        map.cells.at(i).feature &= ~3U;
    }

    for (int dx = 0; first <= last; dx++)
    {
        for (int ty = first; ty <= last; ty++)
        {
            if ((dx == 0) && (ty == y))
            {
                continue;
            }

            for (int sign = 1; sign >= -1; sign -= 2)
            {
                const int tx = x + (sign * dx);

                Cell * cell = mapCell(map, tx, ty);

                if (cell == nullptr)
                {
                    continue;
                }

                queries++;

                if (hasLineOfSight(map, x, y, sightHeight(unit), tx, ty, 0))
                {
                    cell->feature |= 1U;
                }
            }
        }

        if (binary::parity((x + dx)) != 0)
        {
            last--;
        }
        else
        {
            first++;
        }
    }

    return queries;
}
