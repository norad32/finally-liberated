#include "battle/board/occupancy.hpp"
#include "battle/deployment/placement.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_zones.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

bool withinZoneLimits(const Battlefield & battlefield, int side)
{
    std::array<int, DeploymentZones::capacity> points{};
    int total = 0;

    for (const Unit & unit : battlefield.allUnits())
    {
        if (unit.side != side)
        {
            continue;
        }

        total += unit.unitType->price;

        // Strike craft wait off the map.
        if ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U)
        {
            continue;
        }

        for (size_t i = 0; i < battlefield.zones.count; i++)
        {
            if (battlefield.zones.entries.at(i).contains(unit.position.x, unit.position.y))
            {
                points.at(i) += unit.unitType->price;
            }
        }
    }

    for (size_t i = 0; i < battlefield.zones.count; i++)
    {
        // Shares round down, so 25.9% still meets a limit of 25%.
        if ((total > 0) && (board::percent * points.at(i) / total > battlefield.zones.entries.at(i).percentLimit))
        {
            return false;
        }
    }

    return true;
}

bool canPlace(const Battlefield & battlefield, int x, int y)
{
    const Unit & unit = battlefield.units.at(battlefield.selected);
    const Unit * other = routeBlocker(battlefield, unit, x, y);

    if ((other != nullptr) && battlefield.moveInFormation && sameDetachment(*other, unit))
    {
        return battlefield.zones.contains(x, y);
    }

    return canDeployAt(battlefield, unit, x, y);
}

namespace
{

void stride(int dir, int * x, int * y)
{
    *x = step_x.at(dir) * (1 + binary::parity(dir));
    *y = step_y.front().at(dir) + ((binary::parity(dir) != 0) ? step_y.at(1).at(dir) : 0);
}

bool largeVehicle(const Unit & unit)
{
    const UnitClass unitClass = unit.unitType->unitClass();
    return (unitClass >= UnitClass::Walker) && (unitClass <= UnitClass::Titan) && unit.unitType->isWide();
}

/* Lay out rows behind the first unit. A large vehicle takes two cells,
   both beside its neighbour and behind the row in front of it. */
void arrangeFormation(std::span<Unit> units, int dir, int width)
{
    int dx{};
    int dy{};
    int rx{};
    int ry{};
    stride(binary::masked((dir + 4), board::directionMask), &dx, &dy);
    stride(binary::masked((dir + 2), 3U), &rx, &ry);
    int rowX = 0;
    int rowY = 0;
    int x = 0;
    int y = 0;
    int column = 0;

    for (Unit & unit : units)
    {
        const int cells = largeVehicle(unit) ? 2 : 1;

        if (&unit == &units.front())
        {
            column = 0;
        }
        else if (++column == width)
        {
            column = 0;
            rowX += cells * rx;
            rowY += cells * ry;
            x = rowX;
            y = rowY;
        }
        else
        {
            x += cells * dx;
            y += cells * dy;
        }

        unit.formationX = static_cast<int16_t>(x);
        unit.formationY = static_cast<int16_t>(y);
    }
}

bool placeFormation(Battlefield & battlefield, int x, int y, int dir, const Unit & first)
{
    std::array<Position, record_size::unitsPerCard> saved{};
    int n = 0;

    for (; (n < board::unitsPerCard) && (battlefield.selected + n < battlefield.count); n++)
    {
        if ((battlefield.units.at(battlefield.selected + n).side != first.side) ||
            (battlefield.units.at(battlefield.selected + n).detachment != first.detachment))
        {
            break;
        }

        saved.at(n) = battlefield.units.at(battlefield.selected + n).position;
        battlefield.units.at(battlefield.selected + n).position = Position{.x = 0, .y = -3, .facing = 0};
    }

    arrangeFormation(std::span{battlefield.units}.subspan(static_cast<size_t>(battlefield.selected), static_cast<size_t>(n)),
                     dir,
                     battlefield.formationWidth);

    for (int i = 0; i < n; i++)
    {
        Unit & unit = battlefield.units.at(battlefield.selected + i);
        const int tx = x + unit.formationX;
        const int ty = y + unit.formationY;

        if (canDeployAt(battlefield, unit, tx, ty))
        {
            unit.position = Position{.x = tx, .y = ty, .facing = board::standing(dir)};
        }
    }

    for (int i = 0; i < n; i++)
    {
        if (battlefield.units.at(battlefield.selected + i).position.y >= 0)
        {
            continue;
        }

        for (int j = -1; j < n; j++)
        {
            const Position position = saved.at(j < 0 ? i : j);

            if (canDeployAt(battlefield, battlefield.units.at(battlefield.selected + i), position.x, position.y))
            {
                battlefield.units.at(battlefield.selected + i).position =
                    Position{.x = position.x, .y = position.y, .facing = board::standing(dir)};
                break;
            }
        }

        if (battlefield.units.at(battlefield.selected + i).position.y < 0)
        {
            for (int j = 0; j < n; j++)
            {
                battlefield.units.at(battlefield.selected + j).position = saved.at(j);
            }

            return false;
        }
    }

    for (int i = 0; i < n; i++)
    {
        placeAircraft(battlefield, battlefield.units.at(battlefield.selected + i));
    }

    return true;
}

} // namespace

/* Vacate the entire detachment before testing offsets. An unavailable cell falls back to
   the unit's old position, then the others' positions. */
bool placeSelected(Battlefield & battlefield, int x, int y, int direction)
{
    Unit & first = battlefield.units.at(battlefield.selected);

    if (!battlefield.zones.contains(x, y))
    {
        return false;
    }

    if (!battlefield.moveInFormation)
    {
        if (!canDeployAt(battlefield, first, x, y))
        {
            return false;
        }

        first.position = Position{.x = x, .y = y, .facing = board::standing(direction)};
        placeAircraft(battlefield, first);
        return true;
    }

    return placeFormation(battlefield, x, y, direction, first);
}
