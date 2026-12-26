#include "battle/sound.hpp"
#include "battle/view.hpp"
#include "fl/battle.hpp"
#include "fl/buffer.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace routes_rules
{

constexpr int vehicleCategory = 8;
constexpr unsigned cannotEngage = unit_flag::inactive | 0x40000U;
constexpr unsigned parked = 0x400000U;
constexpr int outerCells = 24;
constexpr unsigned hiddenTag = 0x20000000U;
constexpr unsigned reservedTag = 0x10000000U;
constexpr unsigned smallTag = 0x40000000U;
constexpr unsigned spokeTag = 0x800000U;
constexpr unsigned spokeShift = 20U;
constexpr unsigned spokeFlag = 8U;
constexpr int previousHeading = 7;
constexpr int blockedTerrain = 5;
constexpr int fieldTerrain = 7;
constexpr unsigned lowCost = 0x40000000U;
constexpr int passableLimit = 250;
constexpr int maxRuns = 8;
constexpr int costLimit = 248;
constexpr int highPressure = 64;
constexpr int highPressureBias = 33;
constexpr int highPressureStep = 32;
constexpr int lowPressureBias = 15;
constexpr int lowPressureStep = 16;
constexpr unsigned visible = 128U;
constexpr int fallbackMargin = 10;
constexpr int priorityLimit = 254;
constexpr unsigned retreating = 0x10U;
constexpr int halfStep = 8;
constexpr unsigned moveOrFire = 0x10000U;
constexpr int flightClearance = 32;
constexpr int driveFrames = 8;
constexpr unsigned ownerMask = 15U;
constexpr int heightLimit = 15;
constexpr unsigned sideMask = 0xf000000U;
constexpr unsigned occupiedFlag = 8U;
constexpr int occupiedBit = 8;
constexpr unsigned footprintPending = 0x20U;
constexpr unsigned spokeMask = 15U;
constexpr int markerHoldMs = 300;
constexpr int fieldUnit = 3120;
constexpr int markerDurationMs = 450;

} // namespace routes_rules

namespace route_flag
{

constexpr int blocked = 254;
constexpr int impassable = 255;
constexpr unsigned inTransit = 0x2000;
constexpr unsigned moved = 0x800000;

} // namespace route_flag

/* Search order also breaks ties when tracing equal-cost routes. */
namespace
{

constexpr std::array<int, 8> headings = {{7, 1, 3, 5, 6, 0, 2, 4}};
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

int offset(const Map * map, int x, int y)
{
    return (x * map->height) + y + map_limits::rowBias;
}

bool small(const Unit * movingUnit)
{
    const int category = unit_type_flag::kind(movingUnit->unitType->flags);
    return (category == 1) || (category == 3) || (category == routes_rules::vehicleCategory);
}

bool sameDetachment(const Unit * left, const Unit * right)
{
    return (left->detachment == right->detachment) && (left->side == right->side);
}

/* The ring encodes the direction from the anchor. Only reservations
   exclude column zero, and a reserved anchor can still be in column zero. */
int spoke(const Unit * unit, Position position, int x, int y)
{
    if ((unit->unitType->flags & unit_type_flag::wide) == 0U)
    {
        return -1;
    }

    const unsigned mask = unit->unitType->facing.at(board::heading(position.facing));

    for (int d = 0; d < board::directions; d++)
    {
        if (((mask & binary::bit(d)) != 0U) && (position.x + step_x.at(d) == x) &&
            (position.y + step_y.at(binary::parity(position.x)).at(d) == y))
        {
            return d;
        }
    }

    return -1;
}

} // namespace

/* The second ring is tested only by large attackers. Both searches resolve a secondary
   cell back to the defender's anchor. */
Position ringCell(Position center, int parity, int i)
{
    static constexpr std::array<int, 16> x = {{0, 1, 2, 3, 4, 3, 2, 1, 0, -1, -2, -3, -4, -3, -2, -1}};
    static constexpr std::array<int, 16> y = {{-2, -1, -1, 0, 0, 1, 1, 2, 2, 2, 1, 1, 0, 0, -1, -1}};
    const int dx = i < 8 ? step_x.at(i) : x.at(i - 8);
    const int dy = i < 8 ? step_y.at(parity).at(i) : y.at(i - 8) - (binary::parity(i) * parity);
    return Position{.x = center.x + dx, .y = center.y + dy, .facing = 0};
}

bool inContact(const Unit * attacker, const Unit * target)
{
    // As in the original, only the first two armies can be engaged.
    const int engageable = binary::parity(attacker->side) != 0 ? 0 : 1;

    if ((target->side != engageable) || ((attacker->flags & routes_rules::cannotEngage) != 0U) ||
        ((target->flags & unit_flag::inactive) != 0U) ||
        (((attacker->flags & unit_flag::aircraft) != 0U) &&
         (((attacker->flags & routes_rules::parked) != 0U) || (attacker->altitude > board::elevationStep))) ||
        (((target->flags & unit_flag::aircraft) != 0U) && (target->altitude > board::elevationStep)))
    {
        return false;
    }

    const bool wide = (attacker->unitType->flags & 0x800U) != 0U;

    for (int i = 0; i < (wide ? routes_rules::outerCells : board::directions); i++)
    {
        if (wide && (i < board::directions) &&
            ((attacker->unitType->facing.at(board::heading(unitFrame(attacker))) & binary::bit(i)) != 0))
        {
            continue;
        }

        const Position position = ringCell(attacker->position, binary::parity(attacker->position.x), i);

        if (((position.x == target->position.x) && (position.y == target->position.y)) ||
            (spoke(target, target->position, position.x, position.y) >= 0))
        {
            return true;
        }
    }

    return false;
}

uint32_t occupancyAt(const Unit * unit, int x, int y, bool project, int viewer)
{
    if ((unit->unitType == nullptr) || (unit->detachment < 0) || unit->unplaced || ((unit->flags & unit_flag::inactive) != 0U))
    {
        return 0;
    }

    const Position position = project ? unit->route.goal : unit->position;
    unsigned tag = binary::bit(static_cast<int>(binary::highByteShift) + unit->side);
    /* Restore only anchor bits for ordinary units. Large units stay marked invisible until a
       turn or half-step reapplies the viewer's sight to their footprint. */
    const bool hidden = unit->stripped ? (unit->unitType->flags & 0x800U) != 0 : ((unit->flags & binary::bit(viewer)) == 0U);

    if (hidden)
    {
        tag |= routes_rules::hiddenTag;
    }

    if ((position.x == x) && (position.y == y))
    {
        if ((!project && unit->reserved) || ((unit->unitType->flags & unit_type_flag::wide) != 0U))
        {
            tag |= routes_rules::reservedTag;
        }

        if (!unit->stripped && small(unit))
        {
            tag |= routes_rules::smallTag;
        }

        return tag;
    }

    const int d = unit->unmarked_turn && !project ? -1 : spoke(unit, position, x, y);

    if (d >= 0)
    {
        return tag | routes_rules::spokeTag | (static_cast<unsigned>(d) << routes_rules::spokeShift);
    }

    if (!project && ((unit->flags & route_flag::inTransit) != 0U))
    {
        const Position next = unit->route.next;

        if (((next.x == x) && (next.y == y)) || ((x > 0) && (spoke(unit, next, x, y) >= 0)))
        {
            return static_cast<int>(routes_rules::reservedTag);
        }
    }

    return 0;
}

/* Snap Fire changes facing without clearing the old secondary tags. A later cleanup uses
   the new direction and can miss those tags. */
void retainFootprint(Session * session, Unit * unit, int direction)
{
    const Position position = unit->position;

    if (((unit->unitType->flags & unit_type_flag::wide) == 0U) || unit->unmarked_turn ||
        (board::heading(position.facing) == direction))
    {
        return;
    }

    const unsigned mask = unit->unitType->facing.at(board::heading(position.facing));

    for (int d = 0; d < board::directions; d++)
    {
        if ((mask & binary::bit(d)) == 0U)
        {
            continue;
        }

        const int x = position.x + step_x.at(d);
        const int y = position.y + step_y.at(binary::parity(position.x)).at(d);

        if (mapCell(&session->map, x, y) == nullptr)
        {
            continue;
        }

        Cell * cell = &session->map.cells.at(offset(&session->map, x, y));
        cell->retained_tags = occupancyAt(unit, x, y, false, session->owner) >> routes_rules::spokeShift;
    }

    unit->unmarked_turn = true;
}

/* Project the other units for a formation search without mutating the
   live map. During execution their in-flight steps reserve both cells. */
namespace
{

enum class Occupancy : uint8_t
{
    Ignore,
    Live,
    Project,
    Vacate,
    Cover,
    Penalize,
};

struct Occupant
{
    const Unit * unit{};
    uint32_t tags{};
};

Occupant occupant(const Session * session, const Unit * movingUnit, int x, int y, Occupancy mode)
{
    if (mode == Occupancy::Ignore)
    {
        return {};
    }

    const Cell * cell = mapCell(&session->map, x, y);

    if ((cell != nullptr) && (binary::masked(cell->retained_tags, routes_rules::spokeFlag) != 0))
    {
        const int back = board::opposite(board::heading(cell->retained_tags));
        y += step_y.at(binary::parity(x)).at(back);
        x += step_x.at(back);
    }

    // A charge plans its whole path as if its target were already gone.
    const Unit * approached = session->battle ? session->battle->approached : nullptr;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit == movingUnit) || (unit == approached))
        {
            continue;
        }

        const Position position = unit->position;
        /* The AI's 0x71 cover flood projects the detachment without placing it at the speculative
           destinations. */
        const bool project = ((mode == Occupancy::Project) || (mode == Occupancy::Vacate) || (mode == Occupancy::Cover)) &&
                             sameDetachment(unit, movingUnit) &&
                             ((position.x != unit->route.goal.x) || (position.y != unit->route.goal.y));

        if (project && (mode != Occupancy::Project))
        {
            continue;
        }

        if (const uint32_t tags = occupancyAt(unit, x, y, project, session->owner); tags != 0U)
        {
            return {.unit = unit, .tags = tags};
        }
    }

    return {};
}

const Unit * resident(const Session * session, const Unit * movingUnit, int x, int y, Occupancy mode)
{
    return occupant(session, movingUnit, x, y, mode).unit;
}

} // namespace

const Unit * routeBlocker(const Session * session, const Unit * movingUnit, int x, int y)
{
    return resident(session, movingUnit, x, y, Occupancy::Live);
}

namespace
{

bool edge(unsigned mask, int d)
{
    return (mask == 0) || ((mask & binary::bit(d)) != 0) ||
           ((binary::parity(d) != 0) && ((mask & binary::bit(board::diagonalCrossing + (d / 2))) != 0));
}

bool flank(const Map * map, int x, int y, int d, int bend)
{
    const Cell * cell = mapCell(map, x + step_x.at(d), y + step_y.at(binary::parity(x)).at(d));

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

    if ((ground == routes_rules::blockedTerrain) &&
        (binary::masked(cell.feature, board::heightMask) == static_cast<int>(board::heightMask)))
    {
        return true;
    }

    return (ground < routes_rules::blockedTerrain) ||
           ((category == routes_rules::fieldTerrain) && (ground == routes_rules::fieldTerrain));
}

int footprintCost(const Session * session,
                  const Unit * unit,
                  int nx,
                  int ny,
                  Occupancy mode,
                  bool originMarked,
                  unsigned category,
                  int cost)
{
    const bool wide = (unit->unitType->flags & 0x800U) != 0U;
    unsigned mask = unit->unitType->combined_mask;

    if (!wide)
    {
        mask = small(unit) ? 0U : board::setMask;
    }

    for (int i = 0; mask != 0U; i++, mask >>= 1U)
    {
        if ((mask & 1U) == 0U)
        {
            continue;
        }

        const int dir = wide ? i : headings.at(i);
        const int cx = nx + step_x.at(dir);
        const int cy = ny + step_y.at(binary::parity(nx)).at(dir);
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
        const Occupant other = occupant(session, unit, cx, cy, mode);

        if ((other.unit != nullptr) && (wide || ((other.tags & routes_rules::smallTag) == 0U)))
        {
            return route_flag::blocked;
        }

        if (!canClearFlank(*c, wide, category))
        {
            return route_flag::impassable;
        }
    }

    return ((unit->unitType->flags & routes_rules::lowCost) != 0U) ? 1 : cost;
}

/* Each endpoint has its own edge permissions. Cardinal moves additionally have to fit
   through both sides of the corner. */
int destinationCost(const Session * session,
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
    const unsigned category = (unit->unitType->flags >> 4U) & 15U;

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
             !flank(&session->map, x, y, binary::masked((d + routes_rules::previousHeading), board::directionMask), -2)))
        {
            return route_flag::impassable;
        }
    }

    if (resident(session, unit, nx, ny, mode) != nullptr)
    {
        return route_flag::blocked;
    }

    return footprintCost(session, unit, nx, ny, mode, originMarked, category, cost);
}

int price(const Session * session, const Unit * unit, int x, int y, int d, Occupancy mode, bool originMarked)
{
    const int nx = d < 0 ? x : x + step_x.at(d);
    const int ny = d < 0 ? y : y + step_y.at(binary::parity(x)).at(d);
    return destinationCost(session, unit, x, y, nx, ny, d, mode, originMarked);
}

} // namespace

bool canDisembark(const Session * session, const Unit * unit, Position from, int x, int y, int facing)
{
    return destinationCost(session, unit, from.x, from.y, x, y, facing, Occupancy::Live, true) <= routes_rules::passableLimit;
}

bool canLand(const Session * session, const Unit * unit, int x, int y, int direction)
{
    const Position position = unit->position;

    if ((position.x == x) && (position.y == y))
    {
        direction = -1;
    }

    return destinationCost(session, unit, position.x, position.y, x, y, direction, Occupancy::Live, true) <=
           routes_rules::passableLimit;
}

int stepCost(const Session * session, const Unit * unit, int x, int y, int d, bool check)
{
    if (static_cast<unsigned>(d) >= board::directions)
    {
        return route_flag::impassable;
    }

    return price(session, unit, x, y, d, check ? Occupancy::Live : Occupancy::Ignore, true);
}

int placementCost(const Session * session, const Unit * unit, int x, int y, bool check)
{
    return price(session, unit, x, y, -1, check ? Occupancy::Live : Occupancy::Ignore, true);
}

int chooseStep(const Session * session, const Unit * unit, int x, int y, int preferred, bool project)
{
    const auto & scores = session->battle->scores;
    const int here = scores.at(offset(&session->map, x, y));

    if (here <= 1)
    {
        return -1;
    }

    for (int i = (preferred >= 0) && (preferred < board::directions) ? -1 : 0; i < board::directions; i++)
    {
        const int index = i < 0 ? preferred : i;
        const int d = headings.at(index);
        const int nx = x + step_x.at(d);
        const int ny = y + step_y.at(binary::parity(x)).at(d);

        if (mapCell(&session->map, nx, ny) == nullptr)
        {
            continue;
        }

        const int value = scores.at(offset(&session->map, nx, ny));

        if ((value != 0) && (value < here) &&
            (value + price(session, unit, x, y, d, project ? Occupancy::Vacate : Occupancy::Live, false) == here))
        {
            return index;
        }
    }

    return -1;
}

void encodeRoute(const Session * session, Unit * unit, bool project)
{
    Route * route = &unit->route;
    int x = unit->position.x;
    int y = unit->position.y;
    const int first = static_cast<int>((unit->flags & route_flag::inTransit) != 0U);
    route->count = first;

    for (;;)
    {
        const int step = chooseStep(session, unit, x, y, -1, project);

        if (step < 0)
        {
            return;
        }

        const int d = headings.at(step);

        if ((route->count == first) || std::cmp_not_equal(route->runs.at(route->count - 1).direction, d))
        {
            if (route->count == routes_rules::maxRuns)
            {
                return;
            }

            route->runs.at(route->count++) = Run{.length = 0, .direction = static_cast<uint8_t>(d)};
        }

        route->runs.at(route->count - 1).length++;
        y += step_y.at(binary::parity(x)).at(d);
        x += step_x.at(d);
    }
}

/* Cost one at the goal, reverse search for a path, forward flood for the range display.
   The queued coordinates are signed bytes. */
namespace
{

bool acceptCost(Session * session, Occupancy mode, storage::Buffer<uint8_t> & scores, int idx, int & total)
{
    if ((total > routes_rules::costLimit) || std::cmp_greater_equal(total, scores.at(idx)))
    {
        return true;
    }

    if ((mode == Occupancy::Cover) || (mode == Occupancy::Penalize))
    {
        const int value = session->battle->influence.at(idx);
        const int pressure = binary::masked(value, 127U);
        total += pressure > routes_rules::highPressure
                     ? ((pressure - routes_rules::highPressureBias) / routes_rules::highPressureStep) + 4
                     : (pressure + routes_rules::lowPressureBias) / routes_rules::lowPressureStep;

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
    const int value = session->battle->influence.at(idx);

    if (binary::masked(value, routes_rules::visible) != 0)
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

    if ((fallback != 0) && (fallback + routes_rules::fallbackMargin < cost))
    {
        return true;
    }

    return false;
}

bool expandRoute(Session * session, Unit * unit, const RouteNode & node, bool field, Occupancy mode, int & fallback)
{
    Map * map = &session->map;
    auto & scores = session->battle->scores;
    RouteHeap * heap = &session->battle->heap;
    const Position position = unit->position;
    const int x = node.x;
    const int y = binary::signExtend(node.y);

    for (int i = 0; i < board::directions; i++)
    {
        const int d = headings.at(i);
        const int nx = x + step_x.at(d);
        const int ny = y + step_y.at(binary::parity(x)).at(d);

        if (mapCell(map, nx, ny) == nullptr)
        {
            continue;
        }

        const int idx = offset(map, nx, ny);

        if (scores.at(idx) <= node.cost)
        {
            continue;
        }

        const int step =
            field ? price(session, unit, x, y, d, mode, true) : price(session, unit, nx, ny, board::opposite(d), mode, false);
        int total = node.cost + step;

        if (acceptCost(session, mode, scores, idx, total))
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

        if (total + h <= routes_rules::priorityLimit)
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

int search(Session * session, Unit * unit, int tx, int ty, bool field, Occupancy mode)
{
    const Map * map = &session->map;
    const Position position = unit->position;

    if ((mapCell(map, tx, ty) == nullptr) || (mapCell(map, position.x, position.y) == nullptr))
    {
        return 0;
    }

    auto & scores = session->battle->scores;
    memset(scores.data(), UINT8_MAX, static_cast<size_t>(map->width) * map->height);
    RouteHeap * heap = &session->battle->heap;
    heap->count = 0;
    const int start = offset(map, position.x, position.y);
    const int h = field ? 0 : staggeredDistance(position.x, position.y, tx, ty);
    scores.at(offset(map, tx, ty)) = 1;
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

} // namespace

void seekCover(Session * session, Unit * unit)
{
    search(session, unit, unit->position.x, unit->position.y, true, Occupancy::Cover);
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

    const int cost = search(session, unit, x, y, false, Occupancy::Live);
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
        search(session, unit, unit->position.x, unit->position.y, true, Occupancy::Live);
    }

    return session->battle->scores.at(offset(&session->map, x, y)) <= unit->movement + 1;
}

int findRoute(Session * session, Unit * unit, int x, int y, bool field, bool project)
{
    const Occupancy mode = project ? Occupancy::Vacate : Occupancy::Live;
    const int result = search(session, unit, x, y, field, mode);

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

            if ((unit != &mate) && sameDetachment(unit, &mate) &&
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
        battle->terrain_dirty = battle->repaint = true;
    }
}

// The redrawn map shows with the next tick.
void refreshSelection(Session * session)
{
    updateRange(session);
    session->battle->redraw_due |= session->battle->map_stale;
}

namespace
{

bool backtrack(Session * session, Unit * unit, Position * goal)
{
    const Position position = unit->position;
    const int dir = tileDirection(position.x, position.y, goal->x, goal->y, 0);

    while (true)
    {
        goal->y += step_y.at(binary::parity(goal->x)).at(board::opposite(dir));
        goal->x += step_x.at(board::opposite(dir));

        if ((goal->x == position.x) && (goal->y == position.y))
        {
            break;
        }

        if (search(session, unit, goal->x, goal->y, false, Occupancy::Project) != 0)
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

void stop(Game * game, Unit * unit)
{
    battle_sound::stopMotion(*game, *unit);
    unit->position.facing = board::standing(board::heading(unit->position.facing));
    unit->flags &= ~route_flag::inTransit;

    if ((unit->flags & routes_rules::retreating) == 0U)
    {
        unit->flags &= ~route_flag::moved;
    }

    unit->route.active = false;
    unit->route.charging = false;
    unit->route.turning = false;
    unit->route.count = 0;
    unit->route.goal = unit->position;
}

/* Facing holds the requested direction while the SET action turns one octant at a time.
   Ties at four octants are directional. */
int nextHeading(int heading, int goal)
{
    const int delta = heading - goal;
    const int step = (delta < 4) && ((delta <= -4) || (delta > 0)) ? -1 : 1;
    return binary::masked((heading + step), board::directionMask);
}

} // namespace

bool turnUnit(Unit * unit, int d, bool moving)
{
    Route * route = &unit->route;
    const int heading = route->turning ? route->heading : board::heading(unit->position.facing);
    const int delta = heading - d;
    unit->position.facing = board::withHeading(moving ? board::advancing : unit->position.facing, d);
    route->turning = delta != 0;

    if (delta == 0)
    {
        return false;
    }

    if ((unit->unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit->stripped = unit->unmarked_turn = false;
    }

    route->heading = nextHeading(heading, d);
    route->active = moving;
    return true;
}

/* The departure and arrival halves use their own tile's slope. A level crossing can still
   pass over a half-level lip. */
namespace
{

int stepBank(const Map * map, Position from, Position position, bool second)
{
    const Cell * left = mapCell(map, from.x, from.y);
    const Cell * right = mapCell(map, position.x, position.y);
    const Cell * here = second ? right : left;
    const int shape = here->flags >> 7U;
    const int opposite = (second ? left : right)->flags >> 7U;

    if ((binary::masked(here->feature, 4U) == 0) && (shape > 0) && (shape < board::firstFlatTile) &&
        (map->sets.at(binary::masked(here->flags, board::setMask)).kind != 0))
    {
        int rise = binary::masked(right->flags, board::elevationMask) - binary::masked(left->flags, board::elevationMask);

        if ((rise == 0) && ((opposite == 0) || (opposite >= board::firstFlatTile)))
        {
            rise = second ? 1 : -1;
        }

        if (rise > 0)
        {
            return 1;
        }

        return rise < 0 ? 2 : 0;
    }

    return 0;
}

void driveHalf(const Map * map, Unit * unit, Position from, Position position, bool second)
{
    Member * member = &unit->members.at(4);
    const int d = board::heading(position.facing);
    int bank = stepBank(map, from, position, second);

    if (unit->art->drive.at(bank).at(d).front().count == 0)
    {
        bank = 0;
    }

    unit->route.drive_bank = bank;
    unit->route.elapsed = unit->route.frame = 0;
    member->end_x = member->x + (step_x.at(d) * board::elevationStep);
    member->end_y = member->y + ((position.y - from.y) * board::elevationStep) +
                    ((binary::parity(from.x) - binary::parity(position.x)) * routes_rules::halfStep) + board::risePixels(bank);
}

/* Search the occupied goal first. The fallback ring uses the charger's parity even though
   it is centered on the defender. */
bool pursue(Session * session, Unit * unit)
{
    const Position goal = session->units.at(unit->target).position;
    unit->route.runs = {};

    for (int i = -1; i < routes_rules::outerCells; i++)
    {
        const Position position = i < 0 ? goal : ringCell(goal, binary::parity(unit->position.x), i);

        if (routeCost(session, unit, position.x, position.y, true) == 0)
        {
            continue;
        }

        encodeRoute(session, unit, false);

        if (unit->route.count != 0)
        {
            unit->route.goal = goal;
            return true;
        }
    }

    return false;
}

bool reachedContact(Game * game, Unit * unit)
{
    if (!unit->route.charging || !inContact(unit, &game->session.units.at(unit->target)))
    {
        return false;
    }

    unit->route = Route{.goal = unit->position};
    startCloseCombat(game, unit);
    return true;
}

bool pursueContact(Unit * unit, Game * game, Route * route, const Position & position)
{
    if (route->charging && (route->count == 0))
    {
        if ((unit->movement == 0) || !pursue(&game->session, unit))
        {
            stop(game, unit);
            return false;
        }
    }
    else if ((route->count == 0) && ((position.x != route->goal.x) || (position.y != route->goal.y)))
    {
        /* Clear all eight entries, including stale bytes left after a full eight-run segment. */
        memset(route->runs.data(), 0, sizeof route->runs);
        unit->stripped = true;
        findRoute(&game->session, unit, route->goal.x, route->goal.y, false, false);
    }

    return true;
}

bool startDrive(Unit * unit, Game * game, Route * route, const Position & position, int d, bool animate)
{
    const int cost = stepCost(&game->session, unit, position.x, position.y, d, true);

    if ((cost > unit->movement) || (cost >= route_flag::blocked))
    {
        stop(game, unit);

        /* Price the step with the squad's new facing while the leader still displays the preceding
           direction. */
        if (!animate && ((unit->flags & unit_flag::squad) != 0U))
        {
            unit->position.facing = board::standing(d);
        }

        if (animate && ((unit->flags & unit_flag::squad) != 0U) && unit->arrived && (d != board::heading(position.facing)))
        {
            unit->position.facing = board::standing(d);
            route->heading = board::heading(position.facing);
            route->turning = true;
        }

        return false;
    }

    const int speed = binary::signExtend(unit->unitType->speed);
    const int budget = unit->movement + (((unit->flags & 0x20000U) != 0U) ? 0 : speed);

    if (((unit->flags & unit_flag::aircraft) == 0U) &&
        ((((unit->flags & routes_rules::moveOrFire) != 0U) && (budget < 2 * speed)) ||
         ((budget >= speed) && (budget - cost < speed))))
    {
        unit->flags &= ~routes_rules::moveOrFire;

        for (int bank = 0; bank < 4; bank++)
        {
            if (weapon_bank::value(unit->uses, bank) != 0)
            {
                unit->uses -= weapon_bank::cost(bank);
            }
        }

        /* A step after an immediate turn can consume the last use, leaving the active bank
           selected. */
        if (unit->uses != 0)
        {
            weaponProfile(unit, &game->session.battle->bank);
        }
    }

    unit->movement -= cost;
    unit->flags |= route_flag::inTransit;
    route->active = true;
    route->next = Position{
        .x = position.x + step_x.at(d),
        .y = position.y + step_y.at(binary::parity(position.x)).at(d),
        .facing = board::withHeading(route->charging ? board::charging : board::advancing, d),
    };
    route->elapsed = 0;

    /* Unanimated movement retains cover through both halves of the step. Animated movement
       starts a walking pose. */
    if (animate)
    {
        battle_sound::startMotion(*game, *unit);
    }

    return true;
}

/* Snapping to the new heading resets a charge to idle. Arrival checks Snap Fire normally,
   and the next AI order can initiate contact from this cell. */
void snapHeading(Unit & unit, int direction)
{
    unit.position.facing = board::standing(direction);
    unit.route.charging = false;

    if ((unit.unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit.stripped = unit.unmarked_turn = false;
    }
}

bool beginStep(Game * game, Unit * unit)
{
    Route * route = &unit->route;
    const Position position = unit->position;

    if (unit == &game->session.units.at(game->session.selected))
    {
        battle_view::follow(game, unit, battle_view::Framing::UnitOnly);
    }

    if (!pursueContact(unit, game, route, position))
    {
        return false;
    }

    if (route->count == 0)
    {
        stop(game, unit);
        return false;
    }

    const int d = route->runs.front().direction;
    const bool animate = (game->session.turn == game->session.owner) || ((unit->flags & 0x10U) != 0U) ||
                         ((game->options.watch_ai != 0) && ((unit->flags & 1U) != 0U));

    if ((unit->flags & unit_flag::squad) == 0U)
    {
        if (animate && turnUnit(unit, d, true))
        {
            return true;
        }

        if (!animate)
        {
            snapHeading(*unit, d);
        }
    }

    if ((unit->flags & unit_flag::aircraft) != 0U)
    {
        const Cell * to =
            mapCell(&game->session.map, position.x + step_x.at(d), position.y + step_y.at(binary::parity(position.x)).at(d));
        const int obstacle = (to != nullptr) ? binary::masked(to->feature, 0xf0U) : 0;

        if (obstacle > unit->altitude)
        {
            route->active = true;
            route->frame = 0;

            if (adjustFlight(&game->session, unit, obstacle + routes_rules::flightClearance - unit->altitude))
            {
                return true;
            }

            stop(game, unit);
            return false;
        }
    }

    if (!startDrive(unit, game, route, position, d, animate))
    {
        return false;
    }

    if (!animate)
    {
        unit->arrived = false;
        unit->position.facing = route->next.facing;
        scatterSquadMembers(unit, &game->rng);
    }
    else if ((unit->flags & unit_flag::squad) != 0U)
    {
        startWalk(&game->session, unit, &game->rng, false, stepBank(&game->session.map, position, route->next, false));
    }
    else
    {
        unit->position.facing = route->next.facing;
        Member * member = &unit->members.at(4);
        member->x = position.x * board::tilePixels;
        member->y = groundY(&game->session.map, position);
        driveHalf(&game->session.map, unit, position, route->next, false);
    }

    return true;
}

} // namespace

bool continueTurn(Game * game, Unit * unit)
{
    if (unit->route.resume)
    {
        unit->route.resume = false;

        if (unit->movement == 0)
        {
            stop(game, unit);
            return false;
        }

        return beginStep(game, unit);
    }

    if (!unit->route.turning)
    {
        return false;
    }

    if (unit->route.inPlace && (unit->covered || ((unit->flags & unit_flag::squad) == 0U)))
    {
        return turnUnit(unit, board::heading(unit->position.facing), false);
    }

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        for (int i = 0; i < 4; i++)
        {
            if (unit->members.at(i).walking)
            {
                return true;
            }
        }

        /* Turning in place projects a new second-half pose without reserving or charging another
           step. */
        unit->route.turning = false;
        unit->route.active = true;
        unit->route.next = unit->position;
        startWalk(&game->session, unit, &game->rng, true, 0);
        /* The detachment projects onto its final bearing, but the saved pose records just the
           first octant of the turn. */
        unit->squad_pose =
            static_cast<int16_t>(board::standing(nextHeading(unit->route.heading, board::heading(unit->position.facing))));
        return true;
    }

    const int facing = unit->position.facing;

    if ((unit->movement != 0) && beginStep(game, unit))
    {
        return true;
    }

    /* A spent vehicle stops without an arrival callback. */
    stop(game, unit);
    unit->position.facing = facing;
    return false;
}

/* Check the pixel target before each frame. Preserve overshoot within the pose but reset
   the delay at the midpoint. */
namespace
{

bool driveTick(Unit * unit, int elapsed)
{
    Route * route = &unit->route;
    Member * member = &unit->members.at(4);
    const auto & steps = unit->art->drive.at(route->drive_bank).at(board::heading(unit->position.facing));

    if (route->elapsed != 0)
    {
        route->elapsed -= elapsed;
    }

    while (route->elapsed <= 0)
    {
        if ((member->x == member->end_x) && (member->y == member->end_y))
        {
            return true;
        }

        if ((route->frame == routes_rules::driveFrames) || (steps.at(route->frame).count == 0))
        {
            route->frame = 0;
        }

        const Pose * pose = &steps.at(route->frame++);
        member->x += pose->layers.front().dx;
        member->y += pose->layers.front().dy;
        route->elapsed += pose->duration;
    }

    return false;
}

} // namespace

void scanVisibility(Session * session, Unit * movingUnit)
{
    if ((movingUnit->flags & unit_flag::destroyed) != 0U)
    {
        return;
    }

    const Position position = movingUnit->position;
    const unsigned own = binary::bit(movingUnit->side);
    movingUnit->flags = (movingUnit->flags & ~routes_rules::ownerMask) | own;

    for (int i = 0; i < session->count; i++)
    {
        Unit * other = &session->units.at(i);

        if ((other->side == movingUnit->side) || ((other->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        const Position q = other->position;

        if (!lineOfSight(&session->map, position.x, position.y, sightHeight(*movingUnit), q.x, q.y, sightHeight(*other)))
        {
            continue;
        }

        other->flags |= own;
        movingUnit->flags |= binary::bit(other->side);
    }
}

namespace
{

bool obstructed(const Map * map, Position position)
{
    for (int h = 1; h <= routes_rules::heightLimit; h += 2, position.y++)
    {
        const Cell * cell = mapCell(map, position.x, position.y);

        if (cell == nullptr)
        {
            break;
        }

        if (!cell->road && ((cell->feature >> 4U) >= h))
        {
            return true;
        }
    }

    return false;
}

bool markStructure(Session * session, bool all, int fromX, int toX, Map * map, int i)
{
    Structure * structure = &map->objects.at(i);
    Reader reader = structure->footprint;
    bool relevant = all;
    bool occupied = session->battle->markAllStructures;

    while (reader.left != 0U)
    {
        const int dx = static_cast<int16_t>(word(&reader));
        const int dy = static_cast<int16_t>(word(&reader));
        int rows = static_cast<int16_t>(word(&reader)) / 2;
        word(&reader);
        const int x = structure->x + dx;
        int y = structure->y + dy + static_cast<int>((binary::parity(structure->x) == 0) && (binary::parity(dx) != 0));

        if ((x == fromX) || (x == toX))
        {
            relevant = true;
        }

        for (; !occupied && (rows > 0) && (y >= 0); rows--, y--)
        {
            if (mapCell(map, x, y) == nullptr)
            {
                continue;
            }

            for (int j = 0; j < session->count; j++)
            {
                const unsigned tags = occupancyAt(&session->units.at(j), x, y, false, session->owner);

                if (((tags & routes_rules::sideMask) != 0U) && ((tags & routes_rules::hiddenTag) == 0U))
                {
                    occupied = true;
                    break;
                }
            }
        }
    }

    if (!relevant)
    {
        return false;
    }

    const bool changed = (binary::masked(structure->flags, routes_rules::occupiedFlag) != 0) != occupied;
    structure->flags = occupied ? routes_rules::occupiedBit : structure->flags & ~routes_rules::occupiedFlag;
    return changed;
}

/* On entry, scan every building. During a move, scan only the endpoint columns but still
   check each building's whole footprint. */
bool markStructures(Session * session, int fromX, int toX, bool all)
{
    Map * map = &session->map;
    bool changed = false;

    for (int i = 0; i < map->structures; i++)
    {
        changed |= markStructure(session, all, fromX, toX, map, i);
    }

    return changed;
}

} // namespace

void checkStructures(Session * session)
{
    session->battle->terrain_dirty |= markStructures(session, 0, 0, true);
}

void refreshRectangle(Session * session, Position from, Position position)
{
    if ((obstructed(&session->map, from) || obstructed(&session->map, position)) &&
        markStructures(session, from.x, position.x, false) && session->battle)
    {
        session->battle->map_stale = true;
    }
}

/* Check for overlap after clearing the old footprint but before updating coordinates. An
   uncleared spoke resolves to the mover itself and restores the original anchor. */
namespace
{

void clearFootprint(Session * session, const Unit * unit)
{
    const Position from = unit->position;
    Cell * origin = &session->map.cells.at(offset(&session->map, from.x, from.y));
    // An aircraft can cross a wreck. Leaving the cell clears the entire
    // occupancy byte, including the impassable bit, but not the wreck sprite.
    origin->sealed = false;
    origin->reserved = false;
    origin->retained_tags = 0;

    if ((unit->unitType->flags & unit_type_flag::wide) == 0U)
    {
        return;
    }

    const unsigned mask = unit->unitType->facing.at(board::heading(from.facing));

    for (int d = 0; d < board::directions; d++)
    {
        const int x = from.x + step_x.at(d);
        const int y = from.y + step_y.at(binary::parity(from.x)).at(d);

        if (mapCell(&session->map, x, y) == nullptr)
        {
            continue;
        }

        Cell * cell = &session->map.cells.at(offset(&session->map, x, y));

        if ((mask & binary::bit(d)) != 0U)
        {
            cell->retained_tags = 0;
        }
        else if (((unit->flags & routes_rules::footprintPending) != 0U) &&
                 (binary::masked(cell->retained_tags, routes_rules::spokeMask) == board::withHeading(board::directions, d)))
        {
            origin->retained_tags = occupancyAt(unit, from.x, from.y, false, session->owner) >> routes_rules::spokeShift;
        }
    }
}

void midpoint(Session * session, Unit * unit)
{
    Route * route = &unit->route;
    const Position from = unit->position;
    bool reserved = true;

    /* If the phase poll clears the runs during a timed first-half wait, use the displayed
       action. The goal and facing still refer to the interrupted move. */
    if ((route->count == 0) && route->finishing && ((unit->flags & unit_flag::squad) != 0U))
    {
        const int d = binary::masked(unit->members.at(4).action, 7U);
        Position next = {
            .x = from.x + step_x.at(d),
            .y = from.y + step_y.at(binary::parity(from.x)).at(d),
            .facing = board::withHeading(board::advancing, d),
        };

        if (mapCell(&session->map, next.x, next.y) == nullptr)
        {
            next = from;
        }

        /* Clear only the origin. The requested cell is already reserved for the second half. */
        if ((next.x != route->next.x) || (next.y != route->next.y))
        {
            session->map.cells.at(offset(&session->map, route->next.x, route->next.y)).reserved = true;
            reserved = false;
        }

        route->next = next;
    }

    clearFootprint(session, unit);

    /* Clearing the origin can leave secondary cells reserved. Recompute the overlap flag from
       the remaining reservations. */
    if ((unit->unitType->flags & unit_type_flag::wide) != 0U)
    {
        unit->flags &= ~routes_rules::footprintPending;
        const Position position = route->next;
        const unsigned mask = unit->unitType->facing.at(board::heading(position.facing));

        for (int d = 0; d < board::directions; d++)
        {
            if ((mask & binary::bit(d)) == 0U)
            {
                continue;
            }

            const int x = position.x + step_x.at(d);
            const int y = position.y + step_y.at(binary::parity(position.x)).at(d);

            if ((x > 0) && (x < session->map.width) && ((x != from.x) || (y != from.y)) && (spoke(unit, from, x, y) < 0))
            {
                unit->flags |= routes_rules::footprintPending;
            }
        }
    }

    unit->position = route->next;
    unit->unmarked_turn = false;
    session->map.cells.at(offset(&session->map, unit->position.x, unit->position.y)).retained_tags = 0;
    unit->flags = (unit->flags & ~route_flag::inTransit) | route_flag::moved;
    unit->reserved = reserved;
    unit->stripped = false;
    route->elapsed = 0;

    if ((route->count != 0) && ((--route->runs.front().length) == 0U))
    {
        route->count--;
        const auto rest = std::span{route->runs}.subspan(1);
        memmove(route->runs.data(), rest.data(), rest.size_bytes());
    }

    scanVisibility(session, unit);
    refreshRectangle(session, from, unit->position);
}

// The crew of a vehicle starts its idle animation again on every tile.
void restartIdle(Unit & unit)
{
    if ((unit.flags & unit_flag::squad) == 0U)
    {
        unit.pose_frame.at(4) = 0;
        unit.pose_delay.at(4) = 0;
    }
}

/* Off-camera movement delivers both pose callbacks synchronously. Each
   half still scatters the squad, and arrival can interrupt the whole run. */
bool followComputer(Game * game, Unit * unit)
{
    Session * session = &game->session;
    bool started = false;

    while (beginStep(game, unit))
    {
        started = true;

        if ((game->options.watch_ai != 0) && ((unit->flags & 1U) != 0U))
        {
            break;
        }

        const Position from = unit->position;
        midpoint(session, unit);

        if ((game->options.watch_ai != 0) && ((unit->flags & 1U) != 0U))
        {
            if ((unit->flags & unit_flag::squad) != 0U)
            {
                startWalk(session, unit, &game->rng, true, stepBank(&session->map, from, unit->position, true));
            }

            break;
        }

        scatterSquadMembers(unit, &game->rng);
        unit->route.active = false;
        restartIdle(*unit);
        /* Synchronous movement relocates the unit before the animation
           callback installs the new sprite runs, even on a camera pan. */
        unit->pose_pending = true;

        if (reachedContact(game, unit))
        {
            break;
        }

        const bool interrupted = snapFire(game, unit);
        /* After Snap Fire only the leader changes action. Child sprites keep their snapped poses
           until the next order. */
        unit->covered = false;

        if (interrupted)
        {
            /* Return the camera to the arriving unit after Snap Fire pans to the reacting gunner. */
            if (unit == &session->units.at(session->selected))
            {
                battle_view::follow(game, unit, battle_view::Framing::UnitOnly);
            }

            stop(game, unit);
            break;
        }

        // A charge that ends without contact needs a new order.
        if (unit->route.count == 0)
        {
            unit->route.charging = false;
            unit->position.facing = board::standing(board::heading(unit->position.facing));
            break;
        }
    }

    if (started && !unit->route.active && (unit == &session->units.at(session->selected)))
    {
        battle_view::follow(game, unit, battle_view::Framing::UnitOnly);
    }

    return started;
}

} // namespace

void chargeTarget(Game * game, Unit * attacker, const Unit * target)
{
    Session * session = &game->session;
    attacker->target = session->unitIndex(target);
    // The unit keeps its own tile as its goal until it finds a way to the target.
    // The last path is part of the save, so it stays until a new one is found.
    const auto runs = attacker->route.runs;
    attacker->route = Route{.goal = attacker->position, .charging = true};
    attacker->route.runs = runs;
    session->battle->panel_direction = board::heading(attacker->position.facing);
    session->battle->charge_origin = attacker->position;
    attacker->position.facing = board::withHeading(board::charging, board::heading(attacker->position.facing));
    session->action_mode = 1;
    session->moveInFormation = false;
    session->battle->pending = field_action::moving;

    if (session->turn == session->owner)
    {
        reachedContact(game, attacker);
    }
}

namespace
{

bool canAffordStep(const Session & session, const Unit & unit)
{
    if (unit.route.count == 0)
    {
        return true;
    }

    const int direction = unit.route.runs.front().direction;
    const int cost = stepCost(&session, &unit, unit.position.x, unit.position.y, direction, true);
    return (cost <= unit.movement) || (cost >= route_flag::blocked);
}

void leaveHalfTurned(Unit & unit, int heading)
{
    const int goal = board::heading(unit.position.facing);
    unit.position.facing = board::withHeading(board::advancing, goal);

    if (((unit.flags & unit_flag::squad) != 0U) && (goal != heading))
    {
        unit.route.heading = heading;
        unit.route.turning = true;
    }
}

} // namespace

bool computerMove(Game * game, Unit * unit, int x, int y)
{
    Session * session = &game->session;

    if (game->observeRoute != nullptr)
    {
        game->observeRoute("rank_move:1", std::to_underlying(unit->id), x, y);
    }

    unit->route = Route{.goal = {.x = x, .y = y, .facing = 0}};
    unit->stripped = true;

    if (search(session, unit, x, y, false, Occupancy::Penalize) == 0)
    {
        stop(game, unit);
        return false;
    }

    encodeRoute(session, unit, false);
    session->action_mode = 1;
    const int heading = board::heading(unit->position.facing);
    const bool affordable = canAffordStep(*session, *unit);

    /* Keep the destination even if movement must wait for the gunner's recoil to finish. */
    if (unit->recoil == 0)
    {
        followComputer(game, unit);
    }

    // The search can underrate the first step. The order then ends at once, with the unit only
    // half turned.
    if (!affordable && (unit->recoil == 0))
    {
        leaveHalfTurned(*unit, heading);
        return true;
    }

    /* Reselect the mover only after routing. A lingering blast can clear the selection during
       the tile scan, and synchronous Snap Fire can take over the phase on arrival. */
    if (session->battle->pending == 0)
    {
        session->selected = session->unitIndex(unit);
        session->battle->no_selection = false;
        session->battle->pending = field_action::moving;
    }

    return true;
}

void startWithdrawal(Game * game, Unit * unit, Position goal)
{
    unit->route = Route{.goal = goal};
    unit->stripped = true;

    if (findRoute(&game->session, unit, goal.x, goal.y, false, false) > 1)
    {
        beginStep(game, unit);
    }
    else
    {
        stop(game, unit);
    }
}

namespace
{

bool orderUnit(Game * game, Session * session, const Unit * lead, bool & failedSearch, int i)
{
    Unit * f = &session->units.at(i);

    if (((f->flags & unit_flag::inactive) != 0U) || ((f != lead) && (!session->moveInFormation || !sameDetachment(f, lead))))
    {
        return true;
    }

    const Position goal = f->route.goal;

    if (game->observeRoute != nullptr)
    {
        game->observeRoute(
            session->moveInFormation ? "route_group:1" : "battle_input:1", std::to_underlying(f->id), goal.x, goal.y);
    }

    /* A route search restores just the occupant bits at its origin.
       The next formation search re-marks the other moving units. */
    for (int j = 0; session->moveInFormation && (j < session->count); j++)
    {
        if (sameDetachment(f, &session->units.at(j)) && ((session->units.at(j).flags & route_flag::inTransit) != 0U))
        {
            session->units.at(j).stripped = false;
        }
    }

    f->stripped = true;
    memset(f->route.runs.data(), 0, sizeof f->route.runs);

    if (findRoute(session, f, goal.x, goal.y, false, true) <= 1)
    {
        f->route.goal = f->position;

        if (f == lead)
        {
            failedSearch = true;
        }

        return true;
    }

    const Undo prior = {
        .position = f->position,
        .movement = f->movement,
        .uses = f->uses,
        .flags = f->flags,
        .valid = true,
    };
    const int left = session->left;
    const int top = session->top;

    if (beginStep(game, f))
    {
        /* The pan repaints the old channels before the pose changes and the marker departs. */
        const bool panned = (left != session->left) || (top != session->top);

        if (panned && (f == lead))
        {
            session->battle->turn_pending = true;
        }

        f->pose_pending = !panned && ((f->flags & unit_flag::aircraft) == 0U);
        f->undo = prior;
        session->battle->pending = field_action::moving;
    }

    return false;
}

} // namespace

bool issueOrder(Game * game, int x, int y)
{
    Session * session = &game->session;
    Unit * lead = &session->units.at(session->selected);
    const int dx = x - lead->position.x;
    const int dy = y - lead->position.y;

    if ((session->battle->pending != 0) || (lead->movement == 0) || lead->covered || (mapCell(&session->map, x, y) == nullptr))
    {
        return false;
    }

    const int direction = lead->route.turning ? lead->route.heading : board::heading(lead->position.facing);
    /* A pan can repaint the old channels before the new formation scatters and its animation
       clocks reset. */
    memcpy(session->battle->pre_pan_frame.data(), lead->pose_frame.data(), sizeof lead->pose_frame);
    bool failedSearch = false;
    lead->route.goal = Position{.x = x, .y = y, .facing = lead->position.facing};

    for (int i = 0; session->moveInFormation && (i < session->count); i++)
    {
        Unit * unit = &session->units.at(i);

        if ((unit == lead) || !sameDetachment(unit, lead) || ((unit->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        Position goal = {.x = unit->position.x + dx, .y = unit->position.y + dy, .facing = unit->position.facing};

        if ((search(session, unit, goal.x, goal.y, false, Occupancy::Project) == 0) && !backtrack(session, unit, &goal))
        {
            goal = lead->route.goal;

            if (!backtrack(session, unit, &goal))
            {
                continue;
            }
        }

        unit->route.goal = goal;
    }

    for (int i = 0; i < session->count; i++)
    {
        if (orderUnit(game, session, lead, failedSearch, i))
        {
            continue;
        }
    }

    /* A failed search returns zero, unlike a spent route (-1). The next phase poll reattaches
       the marker even though no movement or undo slot was committed. */
    if (session->battle->pending != 0)
    {
        session->action_mode = 1;
    }
    else if (failedSearch)
    {
        session->battle->pending = field_action::moving;
    }

    if (session->battle->pending != 0)
    {
        session->battle->passengerPanelUnit = 0;
        battle_view::clearSelectionMarker(game);
        session->battle->panel_direction = session->moveInFormation ? board::heading(unitFrame(lead)) : direction;

        /* The viewport may pan immediately, before the turning SET
           installs its first channel. Keep the previous air pose until then. */
        if ((lead->flags & unit_flag::aircraft) != 0U)
        {
            session->battle->turn_pending = true;
        }

        session->battle->marker_dx = session->battle->marker_dy = session->battle->marker_dz = 0;
    }

    return session->battle->pending != 0;
}

/* The logical height changes immediately. Both channels retain the original height until
   the first SET step. */
bool adjustFlight(Session * session, Unit * unit, int change)
{
    const Cell * cell = mapCell(&session->map, unit->position.x, unit->position.y);
    const int goal = unit->altitude + change;

    if (((unit->flags & unit_flag::aircraft) == 0U) || (cell == nullptr) || (change == 0) ||
        ((change % board::elevationStep) != 0) || (goal >= board::cruiseAltitude) ||
        ((change < 0) && (goal <= binary::masked(cell->feature, board::heightMask))))
    {
        return false;
    }

    unit->flight_start = unit->altitude;
    unit->flight_floor = binary::masked(cell->feature, board::heightMask);

    /* The marker stays at its original center until attachment records the offset from the
       aircraft's new anchor. */
    if (!unit->route.active && (session->battle->marker_time < routes_rules::markerHoldMs))
    {
        session->battle->marker_dy += change - (change > 0 ? 1 : -1);
    }

    /* Apply the parent's altitude change to every loaded channel, including the secondary
       marker arrows. */
    if (!unit->route.active)
    {
        session->battle->marker_dz += change;
    }

    unit->flight_delta = change;
    unit->flight_delay = 0;
    unit->altitude = goal;
    session->battle->panel_direction = board::heading(unit->position.facing);
    session->battle->pending = field_action::moving;
    return true;
}

namespace
{

void flightTick(Unit * unit, int elapsed)
{
    const int dir = board::heading(unit->position.facing);
    const UnitArt * art = unit->art;
    const Pose * step = &art->flight.at(static_cast<size_t>(unit->flight_delta < 0)).at(dir);

    if (unit->flight_delay != 0)
    {
        unit->flight_delay -= elapsed;
    }

    while ((unit->flight_delay <= 0) && (unit->flight_delta != 0))
    {
        unit->flight_delta += step->layers.front().dy;
        unit->flight_delay += step->duration;
    }
}

} // namespace

namespace
{

bool tickIndependent(int elapsed, Session * session, Unit * unit, Route * r)
{
    if (r->independent && (!r->active || r->turning))
    {
        /* No slow phase poll remains to advance the turn. The SET
           holds its first octant and a later order replaces the run. */
        if (r->turning)
        {
            r->active = false;
        }

        r->independent = false;
    }

    if (r->finishing || r->independent)
    {
        session->battle->finishing_step = true;
    }
    else if ((session->battle->pending != field_action::moving) && (session->battle->pending != field_action::withdraw))
    {
        return true;
    }

    if (unit->flight_delta != 0)
    {
        flightTick(unit, elapsed);
        return true;
    }

    if (!r->active)
    {
        if (unit->arrived)
        {
            walkTick(unit, elapsed);
        }

        if (r->finishing)
        {
            /* Stopping the leader for the announcement leaves each child's run callback active. */
            r->finishing = false;

            for (int j = 0; j < 4; j++)
            {
                if ((unit->rolls.at(j) != 0U) && unit->members.at(j).walking)
                {
                    r->finishing = true;
                }
            }
        }

        return true;
    }

    return false;
}

void finishDelayedStep(Game * game, Unit * unit)
{
    battle_sound::stopMotion(*game, *unit);
    unit->route.active = false;
    unit->position.facing = board::standing(board::heading(unit->position.facing));

    if ((unit->flags & routes_rules::retreating) == 0U)
    {
        unit->flags &= ~route_flag::moved;
    }
}

// Turning a squad repositions its members without entering a cell or triggering Snap Fire.
void advanceSquadTurn(Battle & battle, Unit & unit, int elapsed)
{
    const auto & leader = unit.members.at(4);
    const int x = leader.x;
    const int y = leader.y;

    if (walkTick(&unit, elapsed))
    {
        unit.arrived = true;
        unit.route.active = false;
    }

    if (battle.marker_time >= routes_rules::markerDurationMs)
    {
        battle.marker_dx += leader.x - x;
        battle.marker_dy += leader.y - y;
    }
}

bool advanceTravel(Game * game, int elapsed, Unit * unit, Route * r)
{
    if ((unit->flags & unit_flag::squad) != 0U)
    {
        if (!walkTick(unit, elapsed))
        {
            return true;
        }
    }
    else if (r->turning || !driveTick(unit, elapsed))
    {
        return true;
    }

    if ((unit->flags & route_flag::inTransit) == 0U)
    {
        unit->arrived = (unit->flags & unit_flag::squad) != 0;
        restartIdle(*unit);

        if (r->finishing)
        {
            finishDelayedStep(game, unit);
            return true;
        }

        if (r->resume)
        {
            /* A timed pose prevents chaining and stops the loop. The next phase poll starts it again. */
            battle_sound::stopMotion(*game, *unit);
            r->active = false;
            return true;
        }

        if (reachedContact(game, unit))
        {
            return true;
        }

        if ((!r->charging || ((unit->flags & unit_flag::squad) == 0U)) && snapFire(game, unit))
        {
            stop(game, unit);
        }
        else if ((r->count == 0) && ((unit->position.x != r->goal.x) || (unit->position.y != r->goal.y)))
        {
            /* Chain only while a run remains. At the end of a full segment the phase timer triggers a
               new search. */
            battle_sound::stopMotion(*game, *unit);
            r->active = false;
            r->resume = true;
            r->charging = false;
            unit->position.facing = board::standing(board::heading(unit->position.facing));
        }
        else if (beginStep(game, unit))
        {
            /* Only the leader retries at time zero when its callback chains the next step. */
            if ((unit->flags & unit_flag::squad) != 0U)
            {
                walkTick(unit, 0);
            }
            else if (!r->turning && (unit->flight_delta == 0))
            {
                driveTick(unit, 0);
            }
        }

        return true;
    }

    return false;
}

} // namespace

void advanceRoutes(Game * game, int elapsed)
{
    Session * session = &game->session;
    session->battle->finishing_step = false;

    for (int i = session->count - 1; i >= 0; i--)
    {
        Unit * unit = &session->units.at(i);
        Route * r = &unit->route;

        if (tickIndependent(elapsed, session, unit, r))
        {
            continue;
        }

        if (r->inPlace)
        {
            advanceSquadTurn(*session->battle, *unit, elapsed);
            continue;
        }

        if (advanceTravel(game, elapsed, unit, r))
        {
            continue;
        }

        const Position from = unit->position;
        midpoint(session, unit);

        if ((unit->flags & unit_flag::squad) != 0U)
        {
            startWalk(session, unit, &game->rng, true, stepBank(&session->map, from, unit->position, true));

            if (r->finishing)
            {
                unit->position.facing = from.facing;
            }

            walkTick(unit, 0);
        }
        else
        {
            driveHalf(&session->map, unit, from, unit->position, true);
            driveTick(unit, 0);
        }
    }
}

/* Hidden movement snaps the squad again at the destination. Reset the delay but keep the
   next SET step for sprites whose action and coordinates did not change. */
namespace
{

void snapDestination(Unit * unit, Random * rng)
{
    std::array<int, board::squadMembers> next = {};
    std::array<std::array<int8_t, 2>, board::squadMembers> previous{};
    memcpy(previous.data(), unit->scatter.data(), sizeof previous);

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        const int dir = board::heading(unit->position.facing);

        for (int i = 0; i < board::squadMembers; i++)
        {
            if ((unit->rolls.at(i) == 0U) || (unit->pose_delay.at(i) <= 0) ||
                ((i != 4) && (unit->child_cover != unit->covered)))
            {
                continue;
            }

            const UnitArt * art = memberArt(unit->art, i);
            const int length = unit->covered ? art->cover_frames.at(dir) : art->frames.at(dir);

            if (length != 0)
            {
                next.at(i) = (unit->pose_frame.at(i) + 1) % length;
            }
        }
    }

    scatterSquadMembers(unit, rng);

    for (int i = 0; i < board::squadMembers; i++)
    {
        if (memcmp(previous.at(i).data(), unit->scatter.at(i).data(), sizeof previous.at(i)) == 0)
        {
            unit->pose_frame.at(i) = next.at(i);
        }
    }
}

} // namespace

namespace
{

bool isWaitingAtMidpoint(const Unit & unit)
{
    // A spent squad can finish its order while the leader is idle,
    // before the midpoint callback moves the sprites and logical cell.
    return ((unit.flags & unit_flag::squad) != 0U) && (unit.movement == 0) && (unit.second_half == 0) &&
           (unit.members.at(4).wait != 0);
}

bool resumeRoutes(Game * game, Session * session)
{
    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        /* Poll only the selected route or formation. An unrelated squad can still be finishing a
           previous withdrawal. */
        if ((i != session->selected) &&
            (!session->moveInFormation || !sameDetachment(unit, &session->units.at(session->selected))))
        {
            continue;
        }

        if (unit->flight_delta != 0)
        {
            return true;
        }

        if ((unit->flight_delay != 0) && unit->route.active)
        {
            unit->flight_delay = 0;

            if (beginStep(game, unit))
            {
                return true;
            }
        }

        if (continueTurn(game, unit))
        {
            return true;
        }

        if (unit->route.active && !isWaitingAtMidpoint(*unit))
        {
            return true;
        }

        for (int j = 0; j < board::squadMembers; j++)
        {
            if (unit->members.at(j).walking)
            {
                return true;
            }
        }

        if (unit->route.active)
        {
            unit->route.count = 0;
            unit->route.goal = unit->position;
            unit->route.finishing = true;
            session->battle->finishing_step = true;
            battle_sound::stopMotion(*game, *unit);
        }
    }

    return false;
}

void finishRoutePoll(Game * game, Session * session)
{
    if (session->turn != session->owner)
    {
        Unit * f = &session->units.at(session->selected);

        if ((f->position.x != f->route.goal.x) || (f->position.y != f->route.goal.y))
        {
            if (f->movement == 0)
            {
                stop(game, f);
            }
            else
            {
                session->battle->pending = field_action::moving;

                if (!followComputer(game, f))
                {
                    session->battle->pending = field_action::idle;
                }
            }

            return;
        }

        if ((game->options.watch_ai == 0) || ((f->flags & 1U) == 0U))
        {
            snapDestination(f, &game->rng);
        }

        return;
    }

    Unit & unit = session->units.at(session->selected);

    if (unit.flight_delay == 0)
    {
        if (!unit.route.inPlace || (session->battle->marker_time < 0))
        {
            session->battle->marker_time = 0;
        }

        if (unit.route.finishing)
        {
            session->battle->marker_dx = (unit.position.x - unit.route.next.x) * board::tilePixels;
            session->battle->marker_dy = groundY(&session->map, unit.position) - groundY(&session->map, unit.route.next);
        }
    }

    if (unit.route.inPlace)
    {
        session->battle->projected_spans = false;
        unit.route.inPlace = false;
    }

    unit.flight_delay = 0;
    session->battle->refresh_hint = true;
    refreshSelection(session);
}

} // namespace

void pollRoutes(Game * game)
{
    Session * session = &game->session;
    Unit * selected = &session->units.at(session->selected);

    if ((selected->recoil != 0) && !selected->route.active)
    {
        return;
    }

    if (session->battle->pending == field_action::turnToContact)
    {
        startCloseCombat(game, selected);
        return;
    }

    if (selected->route.charging && !selected->route.active)
    {
        if (reachedContact(game, selected))
        {
            return;
        }

        const bool started = session->turn == session->owner ? beginStep(game, selected) : followComputer(game, selected);

        if (!started && (session->battle->pending == field_action::moving))
        {
            session->battle->pending = field_action::idle;
        }

        return;
    }

    if (resumeRoutes(game, session))
    {
        return;
    }

    session->battle->pending = field_action::idle;

    if (selected->unitType->key == routes_rules::fieldUnit)
    {
        rebuildFields(session);
    }

    finishRoutePoll(game, session);
}

void undoOrder(Game * game)
{
    Session * session = &game->session;
    const Unit * lead = &session->units.at(session->selected);

    for (int i = 0; i < session->count; i++)
    {
        Unit * unit = &session->units.at(i);

        if (!unit->undo.valid || ((unit != lead) && (!session->moveInFormation || !sameDetachment(unit, lead))))
        {
            continue;
        }

        const Position old = unit->position;
        unit->position = unit->undo.position;
        unit->movement = unit->undo.movement;
        unit->uses = unit->undo.uses;
        unit->flags = unit->undo.flags;
        unit->undo.valid = false;
        stop(game, unit);
        scatterSquadMembers(unit, &game->rng);

        if ((unit == lead) && unit->arrived && (session->battle->marker_time >= routes_rules::markerDurationMs))
        {
            /* The follow marker is attached relative to the leader's
               rounded pixel anchor, not relative to the cell. */
            int dx{};
            int dy{};
            memberOffset(unit, 4, &dx, &dy);
            session->battle->marker_dx += dx - (unit->members.at(4).x - (old.x * board::tilePixels));
            session->battle->marker_dy += dy - (unit->members.at(4).y - (old.y * board::tilePixels) -
                                                ((binary::parity(old.x) == 0) ? board::elevationStep : 0));
        }

        unit->arrived = unit->reserved = unit->stripped = false;
        unit->pose_pending = true;
    }

    session->battle->refresh_hint = true;
    refreshSelection(session);
}
