#include "battle/board/occupancy.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/contact.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <cstdint>

namespace
{

constexpr unsigned cannotEngage = unit_flag::inactive | unit_flag::inCloseCombat;
constexpr unsigned reservedTag = 0x10000000U;
constexpr unsigned spokeTag = 0x800000U;
constexpr unsigned spokeShift = 20U;
constexpr unsigned spokeFlag = 8U;
constexpr unsigned spokeMask = 15U;

} // namespace

/* The ring encodes the direction from the anchor. Only reservations
   exclude column zero, and a reserved anchor can still be in column zero. */
int routes::spoke(const Unit & unit, Position position, int x, int y)
{
    if (!unit.unitType->isWide())
    {
        return -1;
    }

    const unsigned mask = unit.unitType->footprintByFacing.at(board::facing(position.facing));

    for (int d = 0; d < board::directions; d++)
    {
        const Position tilePosition = board::adjacent(position, d);

        if (((mask & binary::bit(d)) != 0U) && (tilePosition.x == x) && (tilePosition.y == y))
        {
            return d;
        }
    }

    return -1;
}

/* The second ring is tested only by large attackers. Both searches resolve a secondary
   tile back to the defender's anchor. */
Position ringTile(Position centre, int parity, int i)
{
    static constexpr std::array<int, 16> x = {{0, 1, 2, 3, 4, 3, 2, 1, 0, -1, -2, -3, -4, -3, -2, -1}};
    static constexpr std::array<int, 16> y = {{-2, -1, -1, 0, 0, 1, 1, 2, 2, 2, 1, 1, 0, 0, -1, -1}};
    const int dx = i < 8 ? step_x.at(i) : x.at(i - 8);
    const int dy = i < 8 ? step_y.at(parity).at(i) : y.at(i - 8) - (binary::parity(i) * parity);
    return Position{.x = centre.x + dx, .y = centre.y + dy, .facing = 0};
}

bool inContact(const Unit & attacker, const Unit & target)
{
    return inContactAt(attacker, target, attacker.altitude);
}

bool inContactAt(const Unit & attacker, const Unit & target, int altitude)
{
    // As in the original, only the first two armies can be engaged.
    const int engageable = binary::parity(attacker.armyIndex) != 0 ? 0 : 1;

    if ((target.armyIndex != engageable) || ((attacker.flags & cannotEngage) != 0U) || !target.isActive() ||
        (attacker.isFlyer() && (((attacker.flags & unit_flag::strikeCraft) != 0U) || (altitude > board::elevationStep))) ||
        (target.isFlyer() && (target.altitude > board::elevationStep)))
    {
        return false;
    }

    const bool wide = attacker.unitType->isWide();

    for (int i = 0; i < (wide ? occupancy_rules::outerTiles : board::directions); i++)
    {
        if (wide && (i < board::directions) &&
            ((attacker.unitType->footprintByFacing.at(board::facing(unitFrame(attacker))) & binary::bit(i)) != 0))
        {
            continue;
        }

        const Position position = ringTile(attacker.position, binary::parity(attacker.position.x), i);

        if (sameTile(position, target.position) || (routes::spoke(target, target.position, position.x, position.y) >= 0))
        {
            return true;
        }
    }

    return false;
}

uint32_t occupancyAt(const Unit & unit, int x, int y, bool project, int viewer)
{
    if ((unit.unitType == nullptr) || (unit.detachment < 0) || unit.unplaced || !unit.isActive())
    {
        return 0;
    }

    const Position position = project ? unit.route.goal : unit.position;
    unsigned tag = binary::bit(static_cast<int>(binary::highByteShift) + unit.armyIndex);
    /* Restore only anchor bits for ordinary units. Large units stay marked invisible until a
       rotation or half-step reapplies the viewer's sight to their footprint. */
    const bool hidden = unit.stripped ? unit.unitType->isWide() : !hasLineOfSight(viewer, unit);

    if (hidden)
    {
        tag |= occupancy_rules::hiddenTag;
    }

    if ((position.x == x) && (position.y == y))
    {
        if ((!project && unit.reserved) || unit.unitType->isWide())
        {
            tag |= reservedTag;
        }

        if (!unit.stripped && unit.unitType->isSquad())
        {
            tag |= occupancy_rules::smallTag;
        }

        return tag;
    }

    const int d = unit.unmarkedRotation && !project ? -1 : routes::spoke(unit, position, x, y);

    if (d >= 0)
    {
        return tag | spokeTag | (static_cast<unsigned>(d) << spokeShift);
    }

    if (!project && ((unit.flags & unit_flag::inTransit) != 0U))
    {
        const Position next = unit.route.next;

        if (((next.x == x) && (next.y == y)) || ((x > 0) && (routes::spoke(unit, next, x, y) >= 0)))
        {
            return static_cast<int>(reservedTag);
        }
    }

    return 0;
}

/* Snap Fire changes facing without clearing the old secondary tags. A later cleanup uses
   the new direction and can miss those tags. */
void retainFootprint(Battlefield & battlefield, Unit & unit, int facing)
{
    const Position position = unit.position;

    if (!unit.unitType->isWide() || unit.unmarkedRotation || (board::facing(position.facing) == facing))
    {
        return;
    }

    forEachExtraTile(*unit.unitType,
                     position,
                     [&](Position tilePosition)
                     {
                         if (Tile * tile = mapTile(battlefield.map, tilePosition.x, tilePosition.y))
                         {
                             tile->retainedTags =
                                 occupancyAt(unit, tilePosition.x, tilePosition.y, false, battlefield.viewer) >> spokeShift;
                         }
                     });

    unit.unmarkedRotation = true;
}

Occupant routes::occupant(const Battlefield & battlefield, const Unit & movingUnit, int x, int y, Occupancy mode)
{
    if (mode == Occupancy::Ignore)
    {
        return {};
    }

    const Tile * tile = mapTile(battlefield.map, x, y);

    if ((tile != nullptr) && (binary::masked(tile->retainedTags, spokeFlag) != 0))
    {
        const int back = board::opposite(board::facing(tile->retainedTags));
        const Position anchor = board::adjacent({.x = x, .y = y}, back);
        x = anchor.x;
        y = anchor.y;
    }

    // A charge plans its whole route as if its target were already gone.
    const Unit * approached = battlefield.battle ? battlefield.battle->approached : nullptr;

    for (const Unit & unit : battlefield.allUnits())
    {
        if ((&unit == &movingUnit) || (&unit == approached))
        {
            continue;
        }

        const Position position = unit.position;
        /* The AI's 0x71 cover flood projects the detachment without placing it at the speculative
           destinations. */
        const bool project = ((mode == Occupancy::Project) || (mode == Occupancy::Vacate) || (mode == Occupancy::Cover)) &&
                             sameDetachment(unit, movingUnit) && !sameTile(position, unit.route.goal);

        if (project && (mode != Occupancy::Project))
        {
            continue;
        }

        if (const uint32_t tags = occupancyAt(unit, x, y, project, battlefield.viewer); tags != 0U)
        {
            return {.unit = &unit, .tags = tags};
        }
    }

    return {};
}

const Unit * routes::resident(const Battlefield & battlefield, const Unit & movingUnit, int x, int y, Occupancy mode)
{
    return routes::occupant(battlefield, movingUnit, x, y, mode).unit;
}

const Unit * routeBlocker(const Battlefield & battlefield, const Unit & movingUnit, int x, int y)
{
    return routes::resident(battlefield, movingUnit, x, y, Occupancy::Live);
}

void routes::clearFootprint(Battlefield & battlefield, const Unit & unit)
{
    const Position from = unit.position;
    Tile & origin = battlefield.map.tiles.at(tileIndex(battlefield.map, from.x, from.y));
    // A flyer can cross a wreck. Leaving the tile clears the entire
    // occupancy byte, including the impassable bit, but not the wreck sprite.
    origin.sealed = false;
    origin.reserved = false;
    origin.retainedTags = 0;

    if (!unit.unitType->isWide())
    {
        return;
    }

    const unsigned mask = unit.unitType->footprintByFacing.at(board::facing(from.facing));

    for (int d = 0; d < board::directions; d++)
    {
        const Position tilePosition = board::adjacent(from, d);
        Tile * tile = mapTile(battlefield.map, tilePosition.x, tilePosition.y);

        if (tile == nullptr)
        {
            continue;
        }

        if ((mask & binary::bit(d)) != 0U)
        {
            tile->retainedTags = 0;
        }
        else if (((unit.flags & unit_flag::footprintPending) != 0U) &&
                 (binary::masked(tile->retainedTags, spokeMask) == board::withFacing(board::directions, d)))
        {
            origin.retainedTags = occupancyAt(unit, from.x, from.y, false, battlefield.viewer) >> spokeShift;
        }
    }
}
