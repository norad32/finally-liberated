#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/occupancy.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include <array>
#include <cstdint>

namespace occupancy_rules
{

constexpr int vehicleCategory = 8;
constexpr unsigned cannotEngage = unit_flag::inactive | unit_flag::inCloseCombat;
constexpr unsigned reservedTag = 0x10000000U;
constexpr unsigned spokeTag = 0x800000U;
constexpr unsigned spokeShift = 20U;
constexpr unsigned spokeFlag = 8U;
constexpr unsigned spokeMask = 15U;

} // namespace occupancy_rules

bool routes::small(const Unit * movingUnit)
{
    const int category = unit_type_flag::kind(movingUnit->unitType->flags);
    return (category == 1) || (category == 3) || (category == occupancy_rules::vehicleCategory);
}

bool routes::sameDetachment(const Unit * left, const Unit * right)
{
    return (left->detachment == right->detachment) && (left->side == right->side);
}

/* The ring encodes the direction from the anchor. Only reservations
   exclude column zero, and a reserved anchor can still be in column zero. */
int routes::spoke(const Unit * unit, Position position, int x, int y)
{
    if ((unit->unitType->flags & unit_type_flag::wide) == 0U)
    {
        return -1;
    }

    const unsigned mask = unit->unitType->facing.at(board::heading(position.facing));

    for (int d = 0; d < board::directions; d++)
    {
        const Position tile = board::adjacent(position, d);

        if (((mask & binary::bit(d)) != 0U) && (tile.x == x) && (tile.y == y))
        {
            return d;
        }
    }

    return -1;
}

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

    if ((target->side != engageable) || ((attacker->flags & occupancy_rules::cannotEngage) != 0U) ||
        ((target->flags & unit_flag::inactive) != 0U) ||
        (((attacker->flags & unit_flag::aircraft) != 0U) &&
         (((attacker->flags & unit_flag::strikeCraft) != 0U) || (attacker->altitude > board::elevationStep))) ||
        (((target->flags & unit_flag::aircraft) != 0U) && (target->altitude > board::elevationStep)))
    {
        return false;
    }

    const bool wide = (attacker->unitType->flags & unit_type_flag::wide) != 0U;

    for (int i = 0; i < (wide ? occupancy_rules::outerCells : board::directions); i++)
    {
        if (wide && (i < board::directions) &&
            ((attacker->unitType->facing.at(board::heading(unitFrame(attacker))) & binary::bit(i)) != 0))
        {
            continue;
        }

        const Position position = ringCell(attacker->position, binary::parity(attacker->position.x), i);

        if (((position.x == target->position.x) && (position.y == target->position.y)) ||
            (routes::spoke(target, target->position, position.x, position.y) >= 0))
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
    const bool hidden = unit->stripped ? (unit->unitType->flags & unit_type_flag::wide) != 0 : !isSeenBy(*unit, viewer);

    if (hidden)
    {
        tag |= occupancy_rules::hiddenTag;
    }

    if ((position.x == x) && (position.y == y))
    {
        if ((!project && unit->reserved) || ((unit->unitType->flags & unit_type_flag::wide) != 0U))
        {
            tag |= occupancy_rules::reservedTag;
        }

        if (!unit->stripped && routes::small(unit))
        {
            tag |= occupancy_rules::smallTag;
        }

        return tag;
    }

    const int d = unit->unmarked_turn && !project ? -1 : routes::spoke(unit, position, x, y);

    if (d >= 0)
    {
        return tag | occupancy_rules::spokeTag | (static_cast<unsigned>(d) << occupancy_rules::spokeShift);
    }

    if (!project && ((unit->flags & unit_flag::inTransit) != 0U))
    {
        const Position next = unit->route.next;

        if (((next.x == x) && (next.y == y)) || ((x > 0) && (routes::spoke(unit, next, x, y) >= 0)))
        {
            return static_cast<int>(occupancy_rules::reservedTag);
        }
    }

    return 0;
}

/* Snap Fire changes facing without clearing the old secondary tags. A later cleanup uses
   the new direction and can miss those tags. */
void retainFootprint(MatchState * session, Unit * unit, int direction)
{
    const Position position = unit->position;

    if (((unit->unitType->flags & unit_type_flag::wide) == 0U) || unit->unmarked_turn ||
        (board::heading(position.facing) == direction))
    {
        return;
    }

    forEachExtraTile(*unit->unitType,
                     position,
                     [&](Position tile)
                     {
                         if (Cell * cell = mapCell(&session->map, tile.x, tile.y))
                         {
                             cell->retained_tags =
                                 occupancyAt(unit, tile.x, tile.y, false, session->owner) >> occupancy_rules::spokeShift;
                         }
                     });

    unit->unmarked_turn = true;
}

Occupant routes::occupant(const MatchState * session, const Unit * movingUnit, int x, int y, Occupancy mode)
{
    if (mode == Occupancy::Ignore)
    {
        return {};
    }

    const Cell * cell = mapCell(&session->map, x, y);

    if ((cell != nullptr) && (binary::masked(cell->retained_tags, occupancy_rules::spokeFlag) != 0))
    {
        const int back = board::opposite(board::heading(cell->retained_tags));
        const Position anchor = board::adjacent({.x = x, .y = y}, back);
        x = anchor.x;
        y = anchor.y;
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
                             routes::sameDetachment(unit, movingUnit) &&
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

const Unit * routes::resident(const MatchState * session, const Unit * movingUnit, int x, int y, Occupancy mode)
{
    return routes::occupant(session, movingUnit, x, y, mode).unit;
}

const Unit * routeBlocker(const MatchState * session, const Unit * movingUnit, int x, int y)
{
    return routes::resident(session, movingUnit, x, y, Occupancy::Live);
}

void routes::clearFootprint(MatchState * session, const Unit * unit)
{
    const Position from = unit->position;
    Cell * origin = &session->map.cells.at(cellIndex(session->map, from.x, from.y));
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
        const Position tile = board::adjacent(from, d);
        Cell * cell = mapCell(&session->map, tile.x, tile.y);

        if (cell == nullptr)
        {
            continue;
        }

        if ((mask & binary::bit(d)) != 0U)
        {
            cell->retained_tags = 0;
        }
        else if (((unit->flags & unit_flag::footprintPending) != 0U) &&
                 (binary::masked(cell->retained_tags, occupancy_rules::spokeMask) == board::withHeading(board::directions, d)))
        {
            origin->retained_tags = occupancyAt(unit, from.x, from.y, false, session->owner) >> occupancy_rules::spokeShift;
        }
    }
}
