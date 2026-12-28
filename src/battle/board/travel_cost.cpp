#include "battle/board/travel_cost.hpp"
#include "battle/board/occupancy.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace
{

constexpr int previousFacing = 7;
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

bool canPassFlank(const Map & map, Position from, int d, int bend)
{
    const Position tilePosition = board::adjacent(from, d);
    const Tile * tile = mapTile(map, tilePosition.x, tilePosition.y);

    if ((tile == nullptr) || (tile->crossings == 0U))
    {
        return true;
    }

    const int back = board::opposite(d);
    return ((tile->crossings & binary::bit(back)) != 0) && ((tile->crossings & binary::bit(board::facing(back + bend))) != 0);
}

bool canClearFlank(const Tile & tile, bool wide, UnitClass unitClass)
{
    if (wide && tile.sealed)
    {
        return false;
    }

    const int ground = board::terrainKind(tile.terrain);

    if ((ground == board::impassableTerrain) &&
        (binary::masked(tile.feature, board::heightMask) == static_cast<int>(board::heightMask)))
    {
        return true;
    }

    return (ground < board::impassableTerrain) || ((unitClass == UnitClass::Titan) && (ground == board::barrageTerrain));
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
                  const routes::Step & step,
                  int cost,
                  const Unit ** blocker)
{
    const bool wide = unit.unitType->isWide();
    unsigned mask = unit.unitType->combinedFootprint;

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

        const int direction = wide ? i : routes::facings.at(i);
        const Position tilePosition = board::adjacent(step.to, direction);
        const int cx = tilePosition.x;
        const int cy = tilePosition.y;
        const Tile * c = mapTile(battlefield.map, cx, cy);

        if (c == nullptr)
        {
            continue;
        }

        /* Skip the entire flank, including ground clearance, at the mover's occupied anchor. A
           reverse search clears that tag; reach and cover floods use the sentinel origin instead. */
        if (!wide && step.originMarked && (step.mode != Occupancy::Ignore) && (cx == unit.position.x) &&
            (cy == unit.position.y) && (occupancyAt(unit, cx, cy, false, battlefield.viewer) != 0U))
        {
            continue;
        }

        /* A small unit can lose its tag on the map, for example after a nearby search. It then
           blocks larger units like any other. */
        const Occupant other = routes::occupant(battlefield, unit, cx, cy, step.mode);

        if ((other.unit != nullptr) && (wide || ((other.tags & occupancy_rules::smallTag) == 0U)))
        {
            report(blocker, other.unit);
            return route_flag::blocked;
        }

        if (!canClearFlank(*c, wide, unit.unitType->unitClass()))
        {
            return route_flag::impassable;
        }
    }

    return ((unit.unitType->flags & unit_type_flag::lowCost) != 0U) ? 1 : cost;
}

} // namespace

routes::Step routes::toward(Position from, int direction, Occupancy mode, bool originMarked)
{
    return {
        .from = from,
        .to = direction < 0 ? from : board::adjacent(from, direction),
        .direction = direction,
        .mode = mode,
        .originMarked = originMarked,
    };
}

/* Each endpoint has its own edge permissions. Cardinal moves additionally have to fit
   through both sides of the corner. */
int routes::movementCost(const Battlefield & battlefield, const Unit & unit, const Step & step, const Unit ** blocker)
{
    const int d = step.direction;
    const Tile * from = mapTile(battlefield.map, step.from.x, step.from.y);
    const Tile * tile = mapTile(battlefield.map, step.to.x, step.to.y);
    const size_t category = std::to_underlying(unit.unitType->unitClass());

    if ((from == nullptr) || (tile == nullptr) || (category >= sizeof costs / sizeof costs.front()))
    {
        return route_flag::impassable;
    }

    int cost = costs.at(category).at(board::terrainKind(tile->terrain));

    if (unit.isFlyer())
    {
        return binary::masked(tile->feature, board::heightMask) == static_cast<int>(board::heightMask) ? route_flag::impassable
                                                                                                       : cost;
    }

    if (tile->sealed)
    {
        return route_flag::impassable;
    }

    if (cost == route_flag::impassable)
    {
        if (!tile->road)
        {
            return route_flag::impassable;
        }

        cost = costs.at(category).at(2);
    }

    if (d >= 0)
    {
        if (!canCrossEdge(from->crossings, d) || !canCrossEdge(tile->crossings, board::opposite(d)))
        {
            return route_flag::impassable;
        }

        if ((binary::parity(d) == 0) &&
            (!canPassFlank(battlefield.map, step.from, d + 1, 2) ||
             !canPassFlank(battlefield.map, step.from, binary::masked((d + previousFacing), board::directionMask), -2)))
        {
            return route_flag::impassable;
        }
    }

    if (const Unit * resident = routes::resident(battlefield, unit, step.to.x, step.to.y, step.mode); resident != nullptr)
    {
        report(blocker, resident);
        return route_flag::blocked;
    }

    return footprintCost(battlefield, unit, step, cost, blocker);
}

bool canDisembark(const Battlefield & battlefield, const Unit & unit, Position from, int x, int y, int facing)
{
    const routes::Step step{.from = from, .to = {.x = x, .y = y}, .direction = facing};
    return routes::movementCost(battlefield, unit, step) <= passableLimit;
}

bool canLand(const Battlefield & battlefield, const Unit & unit, int x, int y, int direction)
{
    const Position goal{.x = x, .y = y};
    const routes::Step step{
        .from = unit.position,
        .to = goal,
        .direction = sameTile(unit.position, goal) ? -1 : direction,
    };
    return routes::movementCost(battlefield, unit, step) <= passableLimit;
}

int stepCost(const Battlefield & battlefield, const Unit & unit, int x, int y, int direction, bool check, const Unit ** blocker)
{
    if (static_cast<unsigned>(direction) >= board::directions)
    {
        return route_flag::impassable;
    }

    const Occupancy mode = check ? Occupancy::Live : Occupancy::Ignore;
    return routes::movementCost(battlefield, unit, routes::toward({.x = x, .y = y}, direction, mode), blocker);
}

int placementCost(const Battlefield & battlefield, const Unit & unit, int x, int y, bool check)
{
    const Occupancy mode = check ? Occupancy::Live : Occupancy::Ignore;
    return routes::movementCost(battlefield, unit, routes::toward({.x = x, .y = y}, -1, mode));
}
