#include "battle/movement/travel_cost.hpp"
#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include <array>
#include <cstdint>

namespace travel_rules
{

constexpr int previousHeading = 7;
constexpr int passableLimit = 250;

} // namespace travel_rules

namespace
{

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

} // namespace

namespace
{

bool edge(unsigned mask, int d)
{
    return (mask == 0) || ((mask & binary::bit(d)) != 0) ||
           ((binary::parity(d) != 0) && ((mask & binary::bit(board::diagonalCrossing + (d / 2))) != 0));
}

bool flank(const Map * map, int x, int y, int d, int bend)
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

bool canClearFlank(const Cell & cell, bool wide, unsigned category)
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

    return (ground < board::blockedTerrain) || ((category == unit_kind::titan) && (ground == board::fieldTerrain));
}

int footprintCost(const MatchState * session,
                  const Unit * unit,
                  int nx,
                  int ny,
                  Occupancy mode,
                  bool originMarked,
                  unsigned category,
                  int cost)
{
    const bool wide = (unit->unitType->flags & unit_type_flag::wide) != 0U;
    unsigned mask = unit->unitType->combined_mask;

    if (!wide)
    {
        mask = routes::small(unit) ? 0U : board::setMask;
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
        const Cell * c = mapCell(&session->map, cx, cy);

        if (c == nullptr)
        {
            continue;
        }

        /* Skip the entire flank, including ground clearance, at the mover's occupied anchor. A
           reverse search clears that tag; reach and cover floods use the sentinel origin instead. */
        if (!wide && originMarked && (mode != Occupancy::Ignore) && (cx == unit->position.x) && (cy == unit->position.y) &&
            (occupancyAt(unit, cx, cy, false, session->owner) != 0U))
        {
            continue;
        }

        /* A small unit can lose its tag on the map, for example after a nearby search. It then
           blocks larger units like any other. */
        const Occupant other = routes::occupant(session, unit, cx, cy, mode);

        if ((other.unit != nullptr) && (wide || ((other.tags & occupancy_rules::smallTag) == 0U)))
        {
            return route_flag::blocked;
        }

        if (!canClearFlank(*c, wide, category))
        {
            return route_flag::impassable;
        }
    }

    return ((unit->unitType->flags & unit_type_flag::lowCost) != 0U) ? 1 : cost;
}

/* Each endpoint has its own edge permissions. Cardinal moves additionally have to fit
   through both sides of the corner. */
int destinationCost(const MatchState * session,
                    const Unit * unit,
                    int x,
                    int y,
                    int nx,
                    int ny,
                    int d,
                    Occupancy mode,
                    bool originMarked)
{
    const Cell * from = mapCell(&session->map, x, y);
    const Cell * cell = mapCell(&session->map, nx, ny);
    const auto category = static_cast<unsigned>(unit_type_flag::kind(unit->unitType->flags));

    if ((from == nullptr) || (cell == nullptr) || (category >= sizeof costs / sizeof costs.front()))
    {
        return route_flag::impassable;
    }

    int cost = costs.at(category).at(board::terrainKind(cell->terrain));

    if ((unit->flags & unit_flag::aircraft) != 0U)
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
        if (!edge(from->crossings, d) || !edge(cell->crossings, board::opposite(d)))
        {
            return route_flag::impassable;
        }

        if ((binary::parity(d) == 0) &&
            (!flank(&session->map, x, y, d + 1, 2) ||
             !flank(&session->map, x, y, binary::masked((d + travel_rules::previousHeading), board::directionMask), -2)))
        {
            return route_flag::impassable;
        }
    }

    if (routes::resident(session, unit, nx, ny, mode) != nullptr)
    {
        return route_flag::blocked;
    }

    return footprintCost(session, unit, nx, ny, mode, originMarked, category, cost);
}

} // namespace

int routes::price(const MatchState * session, const Unit * unit, int x, int y, int d, Occupancy mode, bool originMarked)
{
    const Position here{.x = x, .y = y};
    const Position next = d < 0 ? here : board::adjacent(here, d);
    return destinationCost(session, unit, x, y, next.x, next.y, d, mode, originMarked);
}

bool canDisembark(const MatchState * session, const Unit * unit, Position from, int x, int y, int facing)
{
    return destinationCost(session, unit, from.x, from.y, x, y, facing, Occupancy::Live, true) <= travel_rules::passableLimit;
}

bool canLand(const MatchState * session, const Unit * unit, int x, int y, int direction)
{
    const Position position = unit->position;

    if ((position.x == x) && (position.y == y))
    {
        direction = -1;
    }

    return destinationCost(session, unit, position.x, position.y, x, y, direction, Occupancy::Live, true) <=
           travel_rules::passableLimit;
}

int stepCost(const MatchState * session, const Unit * unit, int x, int y, int d, bool check)
{
    if (static_cast<unsigned>(d) >= board::directions)
    {
        return route_flag::impassable;
    }

    return routes::price(session, unit, x, y, d, check ? Occupancy::Live : Occupancy::Ignore, true);
}

int placementCost(const MatchState * session, const Unit * unit, int x, int y, bool check)
{
    return routes::price(session, unit, x, y, -1, check ? Occupancy::Live : Occupancy::Ignore, true);
}
