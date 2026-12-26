#include "battle/route_search.hpp"
#include "battle/occupancy.hpp"
#include "battle/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/ui/battle_view.hpp"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace search_rules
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

} // namespace search_rules

int chooseStep(const Session * session, const Unit * unit, int x, int y, int preferred, bool project)
{
    const auto & scores = session->search.routeCosts;
    const int here = scores.at(cellIndex(session->map, x, y));

    if (here <= 1)
    {
        return -1;
    }

    for (int i = (preferred >= 0) && (preferred < board::directions) ? -1 : 0; i < board::directions; i++)
    {
        const int index = i < 0 ? preferred : i;
        const int d = routes::headings.at(index);
        const Position next = board::adjacent({.x = x, .y = y}, d);

        if (mapCell(&session->map, next.x, next.y) == nullptr)
        {
            continue;
        }

        const int value = scores.at(cellIndex(session->map, next.x, next.y));

        if ((value != 0) && (value < here) &&
            (value + routes::price(session, unit, x, y, d, project ? Occupancy::Vacate : Occupancy::Live, false) == here))
        {
            return index;
        }
    }

    return -1;
}

void encodeRoute(const Session * session, Unit * unit, bool project)
{
    Route * route = &unit->route;
    Position position = unit->position;
    const int first = static_cast<int>((unit->flags & unit_flag::inTransit) != 0U);
    route->count = first;

    for (;;)
    {
        const int step = chooseStep(session, unit, position.x, position.y, -1, project);

        if (step < 0)
        {
            return;
        }

        const int d = routes::headings.at(step);

        if ((route->count == first) || std::cmp_not_equal(route->runs.at(route->count - 1).direction, d))
        {
            if (route->count == search_rules::maxRuns)
            {
                return;
            }

            route->runs.at(route->count++) = Run{.length = 0, .direction = static_cast<uint8_t>(d)};
        }

        route->runs.at(route->count - 1).length++;
        position = board::adjacent(position, d);
    }
}

namespace
{

bool rejectCost(Session * session, Occupancy mode, storage::Buffer<uint8_t> & scores, int idx, int & total)
{
    if ((total > search_rules::costLimit) || std::cmp_greater_equal(total, scores.at(idx)))
    {
        return true;
    }

    if ((mode == Occupancy::Cover) || (mode == Occupancy::Penalize))
    {
        const int value = session->search.influence.at(idx);
        const int pressure = binary::masked(value, 127U);
        total += pressure > search_rules::highPressure
                     ? ((pressure - search_rules::highPressureBias) / search_rules::highPressureStep) + 4
                     : (pressure + search_rules::lowPressureBias) / search_rules::lowPressureStep;

        if (std::cmp_greater_equal(total, scores.at(idx)))
        {
            return true;
        }
    }

    return false;
}

bool foundCover(Session * session, Unit * unit, int idx, int nx, int ny, int total, int cost, int & fallback)
{
    const Map * map = &session->map;
    const int value = session->search.influence.at(idx);

    if (binary::masked(value, board::visibleTile) != 0)
    {
        const bool covered = coverValue(&map->cells.at(idx)) != 0;

        if (covered || (fallback == 0))
        {
            unit->route.goal = Position{.x = nx, .y = ny, .facing = 0};

            if (covered)
            {
                return true;
            }

            fallback = total;
        }
    }

    if ((fallback != 0) && (fallback + search_rules::fallbackMargin < cost))
    {
        return true;
    }

    return false;
}

bool expandRoute(Session * session, Unit * unit, const RouteNode & node, bool field, Occupancy mode, int & fallback)
{
    Map * map = &session->map;
    auto & scores = session->search.routeCosts;
    RouteHeap * heap = &session->search.heap;
    const Position position = unit->position;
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

        const int idx = cellIndex(*map, nx, ny);

        if (scores.at(idx) <= node.cost)
        {
            continue;
        }

        const int step = field ? routes::price(session, unit, x, y, d, mode, true)
                               : routes::price(session, unit, nx, ny, board::opposite(d), mode, false);
        int total = node.cost + step;

        if (rejectCost(session, mode, scores, idx, total))
        {
            continue;
        }

        if ((mode == Occupancy::Cover) && foundCover(session, unit, idx, nx, ny, total, node.cost, fallback))
        {
            return true;
        }

        scores.at(idx) = total;

        if (field && (session->turn == session->owner) && (session->battle->range == 1) && (total <= unit->movement + 1))
        {
            map->cells.at(idx).feature |= 1U;
        }

        const int h = field ? 0 : staggeredDistance(position.x, position.y, nx, ny);

        if (total + h <= search_rules::priorityLimit)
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
int routes::search(Session * session, Unit * unit, int tx, int ty, bool field, Occupancy mode)
{
    const Map * map = &session->map;
    const Position position = unit->position;

    if ((mapCell(map, tx, ty) == nullptr) || (mapCell(map, position.x, position.y) == nullptr))
    {
        return 0;
    }

    auto & scores = session->search.routeCosts;
    memset(scores.data(), UINT8_MAX, static_cast<size_t>(map->width) * map->height);
    RouteHeap * heap = &session->search.heap;
    heap->count = 0;
    const int start = cellIndex(*map, position.x, position.y);
    const int h = field ? 0 : staggeredDistance(position.x, position.y, tx, ty);
    scores.at(cellIndex(*map, tx, ty)) = 1;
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

        if (!field && (node.priority > scores.at(start)))
        {
            break;
        }

        if (!field && (x == position.x) && (y == position.y))
        {
            continue;
        }

        if (field && (mode != Occupancy::Cover) && std::cmp_greater(node.cost, unit->movement))
        {
            break;
        }

        if (expandRoute(session, unit, node, field, mode, fallback))
        {
            return fallback;
        }
    }

    return scores.at(start) == UINT8_MAX ? 0 : scores.at(start);
}

void seekCover(Session * session, Unit * unit)
{
    routes::search(session, unit, unit->position.x, unit->position.y, true, Occupancy::Cover);
}

int routeCost(Session * session, Unit * unit, int x, int y, bool closeCombat)
{
    /* Restore only occupant bits at a real search origin. A reachability flood uses the
       sentinel origin (-1,-1) instead. */
    unit->stripped = true;
    auto & approached = session->battle->approached;
    approached = nullptr;

    if (closeCombat)
    {
        /* As at the origin, preserve only the goal's occupant bits. Extended defenders get their
           footprint stamped again. */
        for (int i = 0; i < session->count; i++)
        {
            Unit * goal = &session->units.at(i);

            if ((goal->position.x == x) && (goal->position.y == y) && ((goal->flags & unit_flag::inactive) == 0U))
            {
                goal->stripped = true;
                approached = goal;
            }
        }
    }

    const int cost = routes::search(session, unit, x, y, false, Occupancy::Live);
    approached = nullptr;
    return cost;
}

bool withinMovement(Session * session, int x, int y)
{
    Unit * unit = &session->units.at(session->selected);

    if (mapCell(&session->map, x, y) == nullptr)
    {
        return false;
    }

    /* If contact ends before the route poll, the last score field still belongs to the reverse
       search from the click. */
    if (!session->battle->route_preview)
    {
        routes::search(session, unit, unit->position.x, unit->position.y, true, Occupancy::Live);
    }

    return session->search.routeCosts.at(cellIndex(session->map, x, y)) <= unit->movement + 1;
}

int findRoute(Session * session, Unit * unit, int x, int y, bool field, bool project)
{
    const Occupancy mode = project ? Occupancy::Vacate : Occupancy::Live;
    const int result = routes::search(session, unit, x, y, field, mode);

    if (!field)
    {
        unit->route.count = 0;

        if (result != 0)
        {
            encodeRoute(session, unit, project);
        }
    }

    return result;
}

void updateRange(Session * session)
{
    Map * map = &session->map;
    Battle * battle = session->battle.get();
    BattleView & view = *session->battleView;
    Unit * unit = &session->units.at(session->selected);
    bool dirty = battle->range != 0;

    if (battle->range == 2)
    {
        plotRange(map, unit, &battle->bank);
    }
    else
    {
        // The movement search projects detachment mates even with the
        // overlay off. Restoring a displaced mate re-marks its current cell.
        for (int i = 0; i < session->count; i++)
        {
            Unit & mate = session->units.at(i);

            if ((unit != &mate) && routes::sameDetachment(unit, &mate) &&
                ((mate.position.x != mate.route.goal.x) || (mate.position.y != mate.route.goal.y)))
            {
                mate.reserved = false;
                mate.stripped = false;
            }
        }

        for (int i = 0; i < map->width * map->height; i++)
        {
            if (binary::masked(map->cells.at(i).feature, 3U) != 0)
            {
                dirty = true;
            }

            map->cells.at(i).feature &= ~3U;
        }

        if (battle->range == 1)
        {
            findRoute(session, unit, unit->position.x, unit->position.y, true, false);
        }
    }

    if (dirty)
    {
        view.terrain_dirty = view.repaint = true;
    }
}

// The redrawn map shows with the next tick.
void refreshSelection(Session * session)
{
    updateRange(session);
    session->battleView->redraw_due |= session->battleView->map_stale;
}

bool routes::backtrack(Session * session, Unit * unit, Position * goal)
{
    const Position position = unit->position;
    const int dir = tileDirection(position.x, position.y, goal->x, goal->y, 0);

    while (true)
    {
        *goal = board::adjacent(*goal, board::opposite(dir));

        if ((goal->x == position.x) && (goal->y == position.y))
        {
            break;
        }

        if (routes::search(session, unit, goal->x, goal->y, false, Occupancy::Project) != 0)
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
