#include "battle/movement/route_search.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/map/sight.hpp"
#include "battle/movement/occupancy.hpp"
#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace
{

constexpr int maxRuns = 8;
constexpr int costLimit = 248;
constexpr int highPressure = 64;
constexpr int highPressureBias = 33;
constexpr int highPressureStep = 32;
constexpr int lowPressureBias = 15;
constexpr int lowPressureStep = 16;
constexpr int fallbackMargin = 10;
constexpr int priorityLimit = 254;

} // namespace

int chooseStep(const Battlefield & battlefield, const Unit & unit, int x, int y, int preferred, bool project)
{
    const auto & scores = battlefield.search.routeCosts;
    const int here = scores.at(cellIndex(battlefield.map, x, y));

    if (here <= 1)
    {
        return -1;
    }

    for (int i = (preferred >= 0) && (preferred < board::directions) ? -1 : 0; i < board::directions; i++)
    {
        const int index = i < 0 ? preferred : i;
        const int d = routes::headings.at(index);
        const Position next = board::adjacent({.x = x, .y = y}, d);

        if (mapCell(battlefield.map, next.x, next.y) == nullptr)
        {
            continue;
        }

        const int value = scores.at(cellIndex(battlefield.map, next.x, next.y));

        if ((value != 0) && (value < here) &&
            (value + routes::price(battlefield, unit, x, y, d, project ? Occupancy::Vacate : Occupancy::Live, false) == here))
        {
            return index;
        }
    }

    return -1;
}

void encodeRoute(const Battlefield & battlefield, Unit & unit, bool project)
{
    Route & route = unit.route;
    Position position = unit.position;
    const int first = static_cast<int>((unit.flags & unit_flag::inTransit) != 0U);
    route.count = first;

    for (;;)
    {
        const int step = chooseStep(battlefield, unit, position.x, position.y, -1, project);

        if (step < 0)
        {
            return;
        }

        const int d = routes::headings.at(step);

        if ((route.count == first) || std::cmp_not_equal(route.runs.at(route.count - 1).direction, d))
        {
            if (route.count == maxRuns)
            {
                return;
            }

            route.runs.at(route.count++) = Run{.length = 0, .direction = static_cast<uint8_t>(d)};
        }

        route.runs.at(route.count - 1).length++;
        position = board::adjacent(position, d);
    }
}

namespace
{

bool rejectCost(Battlefield & battlefield, Occupancy mode, storage::Buffer<uint8_t> & scores, int idx, int & total)
{
    if ((total > costLimit) || std::cmp_greater_equal(total, scores.at(idx)))
    {
        return true;
    }

    if ((mode == Occupancy::Cover) || (mode == Occupancy::Penalize))
    {
        const int value = battlefield.search.influence.at(idx);
        const int pressure = binary::masked(value, 127U);
        total += pressure > highPressure ? ((pressure - highPressureBias) / highPressureStep) + 4
                                         : (pressure + lowPressureBias) / lowPressureStep;

        if (std::cmp_greater_equal(total, scores.at(idx)))
        {
            return true;
        }
    }

    return false;
}

bool foundCover(Battlefield & battlefield, Unit & unit, int idx, int nx, int ny, int total, int cost, int & fallback)
{
    const Map & map = battlefield.map;
    const int value = battlefield.search.influence.at(idx);

    if (binary::masked(value, board::inLineOfSight) != 0)
    {
        const bool covered = coverValue(map.cells.at(idx)) != 0;

        if (covered || (fallback == 0))
        {
            unit.route.goal = Position{.x = nx, .y = ny, .facing = 0};

            if (covered)
            {
                return true;
            }

            fallback = total;
        }
    }

    if ((fallback != 0) && (fallback + fallbackMargin < cost))
    {
        return true;
    }

    return false;
}

bool expandRoute(Battlefield & battlefield, Unit & unit, const RouteNode & node, bool reach, Occupancy mode, int & fallback)
{
    Map & map = battlefield.map;
    auto & scores = battlefield.search.routeCosts;
    RouteHeap * heap = &battlefield.search.heap;
    const Position position = unit.position;
    const int x = node.x;
    const int y = binary::signExtend(node.y);

    for (int i = 0; i < board::directions; i++)
    {
        const int d = routes::headings.at(i);
        const Position next = board::adjacent({.x = x, .y = y}, d);
        const int nx = next.x;
        const int ny = next.y;

        if (mapCell(map, nx, ny) == nullptr)
        {
            continue;
        }

        const int idx = cellIndex(map, nx, ny);

        if (scores.at(idx) <= node.cost)
        {
            continue;
        }

        const int step = reach ? routes::price(battlefield, unit, x, y, d, mode, true)
                               : routes::price(battlefield, unit, nx, ny, board::opposite(d), mode, false);
        int total = node.cost + step;

        if (rejectCost(battlefield, mode, scores, idx, total))
        {
            continue;
        }

        if ((mode == Occupancy::Cover) && foundCover(battlefield, unit, idx, nx, ny, total, node.cost, fallback))
        {
            return true;
        }

        scores.at(idx) = total;

        if (reach && (battlefield.turn == battlefield.viewer) && (battlefield.battle->range == 1) &&
            (total <= unit.movement + 1))
        {
            map.cells.at(idx).feature |= 1U;
        }

        const int h = reach ? 0 : staggeredDistance(position.x, position.y, nx, ny);

        if (total + h <= priorityLimit)
        {
            pushRoute(heap,
                      RouteNode{
                          .priority = static_cast<uint8_t>(total + h),
                          .cost = static_cast<uint8_t>(total),
                          .estimate = static_cast<uint8_t>(h),
                          .x = static_cast<uint8_t>(nx),
                          .y = static_cast<uint8_t>(ny),
                      });
        }
    }

    return false;
}

} // namespace

/* Cost one at the goal, reverse search for a path, forward flood for the range display.
   The queued coordinates are signed bytes. */
int routes::search(Battlefield & battlefield, Unit & unit, int tx, int ty, bool reach, Occupancy mode)
{
    const Map & map = battlefield.map;
    const Position position = unit.position;

    if ((mapCell(map, tx, ty) == nullptr) || (mapCell(map, position.x, position.y) == nullptr))
    {
        return 0;
    }

    auto & scores = battlefield.search.routeCosts;
    memset(scores.data(), UINT8_MAX, static_cast<size_t>(map.width) * map.height);
    RouteHeap * heap = &battlefield.search.heap;
    heap->count = 0;
    const int start = cellIndex(map, position.x, position.y);
    const int h = reach ? 0 : staggeredDistance(position.x, position.y, tx, ty);
    scores.at(cellIndex(map, tx, ty)) = 1;
    pushRoute(heap,
              RouteNode{
                  .priority = static_cast<uint8_t>(h + 1),
                  .cost = static_cast<uint8_t>(1),
                  .estimate = static_cast<uint8_t>(h),
                  .x = static_cast<uint8_t>(tx),
                  .y = static_cast<uint8_t>(ty),
              });
    RouteNode node{};
    int fallback = 0;

    while (popRoute(heap, &node))
    {
        const int x = node.x;
        const int y = binary::signExtend(node.y);

        if (!reach && (node.priority > scores.at(start)))
        {
            break;
        }

        if (!reach && (x == position.x) && (y == position.y))
        {
            continue;
        }

        if (reach && (mode != Occupancy::Cover) && std::cmp_greater(node.cost, unit.movement))
        {
            break;
        }

        if (expandRoute(battlefield, unit, node, reach, mode, fallback))
        {
            return fallback;
        }
    }

    return scores.at(start) == UINT8_MAX ? 0 : scores.at(start);
}

void seekCover(Battlefield & battlefield, Unit & unit)
{
    routes::search(battlefield, unit, unit.position.x, unit.position.y, true, Occupancy::Cover);
}

int routeCost(Battlefield & battlefield, Unit & unit, int x, int y, bool closeCombat)
{
    /* Restore only occupant bits at a real search origin. A reachability flood uses the
       sentinel origin (-1,-1) instead. */
    unit.stripped = true;
    auto & approached = battlefield.battle->approached;
    approached = nullptr;

    if (closeCombat)
    {
        /* As at the origin, preserve only the goal's occupant bits. Extended defenders get their
           footprint stamped again. */
        for (Unit & goal : battlefield.allUnits())
        {
            if ((goal.position.x == x) && (goal.position.y == y) && goal.isActive())
            {
                goal.stripped = true;
                approached = &goal;
            }
        }
    }

    const int cost = routes::search(battlefield, unit, x, y, false, Occupancy::Live);
    approached = nullptr;
    return cost;
}

bool withinMovement(Battlefield & battlefield, int x, int y)
{
    Unit & unit = battlefield.units.at(battlefield.selected);

    if (mapCell(battlefield.map, x, y) == nullptr)
    {
        return false;
    }

    /* If contact ends before the route poll, the last score field still belongs to the reverse
       search from the click. */
    if (!battlefield.battle->routePreview)
    {
        routes::search(battlefield, unit, unit.position.x, unit.position.y, true, Occupancy::Live);
    }

    return battlefield.search.routeCosts.at(cellIndex(battlefield.map, x, y)) <= unit.movement + 1;
}

int findRoute(Battlefield & battlefield, Unit & unit, int x, int y, bool reach, bool project)
{
    const Occupancy mode = project ? Occupancy::Vacate : Occupancy::Live;
    const int result = routes::search(battlefield, unit, x, y, reach, mode);

    if (!reach)
    {
        unit.route.count = 0;

        if (result != 0)
        {
            encodeRoute(battlefield, unit, project);
        }
    }

    return result;
}

bool updateRange(Battlefield & battlefield)
{
    Map & map = battlefield.map;
    Battle * battle = battlefield.battle.get();
    Unit & unit = battlefield.units.at(battlefield.selected);
    bool dirty = battle->range != 0;

    if (battle->range == 2)
    {
        plotRange(map, unit, &battle->bank);
    }
    else
    {
        // The movement search projects detachment mates even with the
        // overlay off. Restoring a displaced mate re-marks its current cell.
        for (Unit & mate : battlefield.allUnits())
        {
            if ((&unit != &mate) && sameDetachment(unit, mate) && !sameTile(mate.position, mate.route.goal))
            {
                mate.reserved = false;
                mate.stripped = false;
            }
        }

        for (int i = 0; i < map.width * map.height; i++)
        {
            if (binary::masked(map.cells.at(i).feature, 3U) != 0)
            {
                dirty = true;
            }

            map.cells.at(i).feature &= ~3U;
        }

        if (battle->range == 1)
        {
            findRoute(battlefield, unit, unit.position.x, unit.position.y, true, false);
        }
    }

    return dirty;
}

bool routes::backtrack(Battlefield & battlefield, Unit & unit, Position * goal)
{
    const Position position = unit.position;
    const int dir = tileDirection(position.x, position.y, goal->x, goal->y, 0);

    while (true)
    {
        *goal = board::adjacent(*goal, board::opposite(dir));

        if (sameTile(*goal, position))
        {
            break;
        }

        if (routes::search(battlefield, unit, goal->x, goal->y, false, Occupancy::Project) != 0)
        {
            return true;
        }

        if (tileDirection(position.x, position.y, goal->x, goal->y, 0) != dir)
        {
            break;
        }
    }

    return false;
}
