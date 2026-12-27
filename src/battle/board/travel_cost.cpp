#include "battle/board/travel_cost.hpp"
#include "battle/board/occupancy.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace
{

constexpr int previousHeading = 7;
constexpr int passableLimit = 250;

constexpr std::array<std::array<uint8_t, 8>, 10> costs = {
    {
        {7, 1, 3, 5, 6, 0, 2, 4},
        {2, 3, 1, 2, 255, 255, 2, 255},
        {2, 2, 1, 255, 2, 255, 255, 255},
        {2, 3, 1, 2, 255, 255, 255, 255},
        {2, 3, 1, 255, 2, 255, 255, 255},
        {2, 4, 1, 255, 2, 255, 255, 255},
        {2, 2, 1, 255, 2, 255, 255, 255},
        {2, 2, 1, 255, 2, 255, 255, 3},
        {2, 4, 1, 255, 255, 255, 255, 255},
        {1, 1, 1, 1, 1, 1, 1, 1},
    },
};

bool canCrossEdge(unsigned mask, int d)
{
    return (mask == 0) || ((mask & binary::bit(d)) != 0) ||
           ((binary::parity(d) != 0) && ((mask & binary::bit(board::diagonalCrossing + (d / 2))) != 0));
}

bool canPassFlank(const Map & map, int x, int y, int d, int bend)
{
    const Position tile = board::adjacent({.x = x, .y = y}, d);
    const Cell * cell = mapCell(map, tile.x, tile.y);

    if ((cell == nullptr) || (cell->crossings == 0U))
    {
        return true;
    }

    const int back = board::opposite(d);
    return ((cell->crossings & binary::bit(back)) != 0) && ((cell->crossings & binary::bit(board::heading(back + bend))) != 0);
}

bool canClearFlank(const Cell & cell, bool wide, UnitClass unitClass)
{
    if (wide && cell.sealed)
    {
        return false;
    }

    const int ground = board::terrainKind(cell.terrain);

    if ((ground == board::blockedTerrain) &&
        (binary::masked(cell.feature, board::heightMask) == static_cast<int>(board::heightMask)))
    {
        return true;
    }

    return (ground < board::blockedTerrain) || ((unitClass == UnitClass::Titan) && (ground == board::fieldTerrain));
}

void report(const Unit ** blocker, const Unit * unit)
{
    if (blocker != nullptr)
    {
        *blocker = unit;
    }
}

int footprintCost(const Battlefield & battlefield,
                  const Unit & unit,
                  int nx,
                  int ny,
                  Occupancy mode,
                  bool originMarked,
                  UnitClass unitClass,
                  int cost,
                  const Unit ** blocker)
{
    const bool wide = unit.unitType->isWide();
    unsigned mask = unit.unitType->combined_mask;

    if (!wide)
    {
        mask = unit.unitType->isSquad() ? 0U : board::setMask;
    }

    for (int i = 0; mask != 0U; i++, mask >>= 1U)
    {
        if ((mask & 1U) == 0U)
        {
            continue;
        }

        const int dir = wide ? i : routes::headings.at(i);
        const Position tile = board::adjacent({.x = nx, .y = ny}, dir);
        const int cx = tile.x;
        const int cy = tile.y;
        const Cell * c = mapCell(battlefield.map, cx, cy);

        if (c == nullptr)
        {
            continue;
        }

        /* Skip the entire flank, including ground clearance, at the mover's occupied anchor. A
           reverse search clears that tag; reach and cover floods use the sentinel origin instead. */
        if (!wide && originMarked && (mode != Occupancy::Ignore) && (cx == unit.position.x) && (cy == unit.position.y) &&
            (occupancyAt(unit, cx, cy, false, battlefield.viewer) != 0U))
        {
            continue;
        }

        /* A small unit can lose its tag on the map, for example after a nearby search. It then
           blocks larger units like any other. */
        const Occupant other = routes::occupant(battlefield, unit, cx, cy, mode);

        if ((other.unit != nullptr) && (wide || ((other.tags & occupancy_rules::smallTag) == 0U)))
        {
            report(blocker, other.unit);
            return route_flag::blocked;
        }

        if (!canClearFlank(*c, wide, unitClass))
        {
            return route_flag::impassable;
        }
    }

    return ((unit.unitType->flags & unit_type_flag::lowCost) != 0U) ? 1 : cost;
}

/* Each endpoint has its own edge permissions. Cardinal moves additionally have to fit
   through both sides of the corner. */
int destinationCost(const Battlefield & battlefield,
                    const Unit & unit,
                    int x,
                    int y,
                    int nx,
                    int ny,
                    int d,
                    Occupancy mode,
                    bool originMarked,
                    const Unit ** blocker = nullptr)
{
    const Cell * from = mapCell(battlefield.map, x, y);
    const Cell * cell = mapCell(battlefield.map, nx, ny);
    const UnitClass unitClass = unit.unitType->unitClass();
    const size_t category = std::to_underlying(unitClass);

    if ((from == nullptr) || (cell == nullptr) || (category >= sizeof costs / sizeof costs.front()))
    {
        return route_flag::impassable;
    }

    int cost = costs.at(category).at(board::terrainKind(cell->terrain));

    if (unit.isAircraft())
    {
        return binary::masked(cell->feature, board::heightMask) == static_cast<int>(board::heightMask) ? route_flag::impassable
                                                                                                       : cost;
    }

    if (cell->sealed)
    {
        return route_flag::impassable;
    }

    if (cost == route_flag::impassable)
    {
        if (!cell->road)
        {
            return route_flag::impassable;
        }

        cost = costs.at(category).at(2);
    }

    if (d >= 0)
    {
        if (!canCrossEdge(from->crossings, d) || !canCrossEdge(cell->crossings, board::opposite(d)))
        {
            return route_flag::impassable;
        }

        if ((binary::parity(d) == 0) &&
            (!canPassFlank(battlefield.map, x, y, d + 1, 2) ||
             !canPassFlank(battlefield.map, x, y, binary::masked((d + previousHeading), board::directionMask), -2)))
        {
            return route_flag::impassable;
        }
    }

    if (const Unit * resident = routes::resident(battlefield, unit, nx, ny, mode); resident != nullptr)
    {
        report(blocker, resident);
        return route_flag::blocked;
    }

    return footprintCost(battlefield, unit, nx, ny, mode, originMarked, unitClass, cost, blocker);
}

} // namespace

int routes::price(const Battlefield & battlefield,
                  const Unit & unit,
                  int x,
                  int y,
                  int d,
                  Occupancy mode,
                  bool originMarked,
                  const Unit ** blocker)
{
    const Position here{.x = x, .y = y};
    const Position next = d < 0 ? here : board::adjacent(here, d);
    return destinationCost(battlefield, unit, x, y, next.x, next.y, d, mode, originMarked, blocker);
}

bool canDisembark(const Battlefield & battlefield, const Unit & unit, Position from, int x, int y, int facing)
{
    return destinationCost(battlefield, unit, from.x, from.y, x, y, facing, Occupancy::Live, true) <= passableLimit;
}

bool canLand(const Battlefield & battlefield, const Unit & unit, int x, int y, int direction)
{
    const Position position = unit.position;

    if ((position.x == x) && (position.y == y))
    {
        direction = -1;
    }

    return destinationCost(battlefield, unit, position.x, position.y, x, y, direction, Occupancy::Live, true) <= passableLimit;
}

int stepCost(const Battlefield & battlefield, const Unit & unit, int x, int y, int direction, bool check, const Unit ** blocker)
{
    if (static_cast<unsigned>(direction) >= board::directions)
    {
        return route_flag::impassable;
    }

    return routes::price(battlefield, unit, x, y, direction, check ? Occupancy::Live : Occupancy::Ignore, true, blocker);
}

int placementCost(const Battlefield & battlefield, const Unit & unit, int x, int y, bool check)
{
    return routes::price(battlefield, unit, x, y, -1, check ? Occupancy::Live : Occupancy::Ignore, true);
}
