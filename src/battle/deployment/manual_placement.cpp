#include "battle/board/occupancy.hpp"
#include "battle/deployment/placement.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/record_size.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>

bool withinDeploymentAreaLimits(const Battlefield & battlefield, int armyIndex)
{
    std::array<int, DeploymentAreas::capacity> areaCost{};
    int total = 0;

    for (const Unit & unit : battlefield.allUnits())
    {
        if (unit.armyIndex != armyIndex)
        {
            continue;
        }

        total += unit.unitType->cost;

        if ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U)
        {
            continue;
        }

        for (size_t i = 0; i < battlefield.deploymentAreas.count; i++)
        {
            if (battlefield.deploymentAreas.entries.at(i).contains(unit.position.x, unit.position.y))
            {
                areaCost.at(i) += unit.unitType->cost;
            }
        }
    }

    for (size_t i = 0; i < battlefield.deploymentAreas.count; i++)
    {
        // Shares round down, so 25.9% still meets a limit of 25%.
        if ((total > 0) && (board::percent * areaCost.at(i) / total > battlefield.deploymentAreas.entries.at(i).percentLimit))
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
        return battlefield.deploymentAreas.contains(x, y);
    }

    return canDeployAt(battlefield, unit, x, y);
}

namespace
{

void stride(int direction, int * x, int * y)
{
    *x = step_x.at(direction) * (1 + binary::parity(direction));
    *y = step_y.front().at(direction) + ((binary::parity(direction) != 0) ? step_y.at(1).at(direction) : 0);
}

bool largeVehicle(const Unit & unit)
{
    const UnitClass unitClass = unit.unitType->unitClass();
    return (unitClass >= UnitClass::Walker) && (unitClass <= UnitClass::Titan) && unit.unitType->isWide();
}

void arrangeFormation(std::span<Unit> units, int facing, int width)
{
    int dx{};
    int dy{};
    int rx{};
    int ry{};
    stride(binary::masked((facing + 4), board::directionMask), &dx, &dy);
    stride(binary::masked((facing + 2), 3U), &rx, &ry);
    int rowX = 0;
    int rowY = 0;
    int x = 0;
    int y = 0;
    int column = 0;

    for (Unit & unit : units)
    {
        const int tiles = largeVehicle(unit) ? 2 : 1;

        if (&unit == &units.front())
        {
            column = 0;
        }
        else if (++column == width)
        {
            column = 0;
            rowX += tiles * rx;
            rowY += tiles * ry;
            x = rowX;
            y = rowY;
        }
        else
        {
            x += tiles * dx;
            y += tiles * dy;
        }

        unit.formationX = static_cast<int16_t>(x);
        unit.formationY = static_cast<int16_t>(y);
    }
}

bool findVacancy(const Battlefield & battlefield, Unit & unit, int facing, std::span<const Position> saved)
{
    for (const Position position : saved)
    {
        if (canDeployAt(battlefield, unit, position.x, position.y))
        {
            unit.position = {.x = position.x, .y = position.y, .facing = board::standing(facing)};
            return true;
        }
    }

    const Map & map = battlefield.map;
    for (int x = 0; x < map.width; x++)
    {
        for (int y = -map_limits::rowBias; y < map.height - map_limits::rowBias; y++)
        {
            if (canDeployAt(battlefield, unit, x, y))
            {
                unit.position = {.x = x, .y = y, .facing = board::standing(facing)};
                return true;
            }
        }
    }

    return false;
}

bool placeFormation(Battlefield & battlefield, int x, int y, int facing, const Unit & first)
{
    std::array<Position, record_size::unitsPerCard> saved{};
    int n = 0;

    for (; (n < board::unitsPerCard) && (battlefield.selected + n < battlefield.count); n++)
    {
        if ((battlefield.units.at(battlefield.selected + n).armyIndex != first.armyIndex) ||
            (battlefield.units.at(battlefield.selected + n).detachment != first.detachment))
        {
            break;
        }

        saved.at(n) = battlefield.units.at(battlefield.selected + n).position;
        battlefield.units.at(battlefield.selected + n).position = Position{.x = 0, .y = -3, .facing = 0};
    }

    arrangeFormation(std::span{battlefield.units}.subspan(static_cast<size_t>(battlefield.selected), static_cast<size_t>(n)),
                     facing,
                     battlefield.lineFormation);

    for (int i = 0; i < n; i++)
    {
        Unit & unit = battlefield.units.at(battlefield.selected + i);
        const int tx = x + unit.formationX;
        const int ty = y + unit.formationY;

        if (canDeployAt(battlefield, unit, tx, ty))
        {
            unit.position = Position{.x = tx, .y = ty, .facing = board::standing(facing)};
        }
    }

    for (int i = 0; i < n; i++)
    {
        Unit & unit = battlefield.units.at(battlefield.selected + i);
        if (unit.position.y >= 0)
        {
            continue;
        }

        const Position previous = saved.at(i);
        if (canDeployAt(battlefield, unit, previous.x, previous.y))
        {
            unit.position = {.x = previous.x, .y = previous.y, .facing = board::standing(facing)};
            continue;
        }

        if (!findVacancy(battlefield, unit, facing, std::span{saved}.first(n)))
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
        placeFlyer(battlefield, battlefield.units.at(battlefield.selected + i));
    }

    return true;
}

} // namespace

/* Vacate the entire detachment before testing offsets. An unavailable tile falls back to
   the unit's old position, then the others' positions, then the first vacancy by column. */
bool placeSelected(Battlefield & battlefield, int x, int y, int facing)
{
    Unit & first = battlefield.units.at(battlefield.selected);

    if (!battlefield.deploymentAreas.contains(x, y))
    {
        return false;
    }

    if (!battlefield.moveInFormation)
    {
        if (!canDeployAt(battlefield, first, x, y))
        {
            return false;
        }

        first.position = Position{.x = x, .y = y, .facing = board::standing(facing)};
        placeFlyer(battlefield, first);
        return true;
    }

    return placeFormation(battlefield, x, y, facing, first);
}
