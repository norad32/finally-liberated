#include "fl/battle/range_overlay.hpp"
#include "battle/board/occupancy.hpp"
#include "battle/movement/route_search.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/buffer.hpp"
#include "fl/io/reader.hpp"

/* The overlay tests direct visibility at maximum range, even for indirect weapons with a
   minimum. Both sweeps include the center column. */
int plotRange(Map & map, const Unit & unit, int * bank)
{
    const WeaponProfile profile = weaponProfile(unit, *bank);
    *bank = profile.bank;
    const int x = unit.position.x;
    const int y = unit.position.y;
    int first = y - profile.maximum;
    int last = y + profile.maximum;
    int queries = 0;

    for (int i = 0; i < map.width * map.height; i++)
    {
        map.cells.at(i).feature &= ~3U;
    }

    for (int dx = 0; first <= last; dx++)
    {
        for (int ty = first; ty <= last; ty++)
        {
            if ((dx == 0) && (ty == y))
            {
                continue;
            }

            for (int sign = 1; sign >= -1; sign -= 2)
            {
                const int tx = x + (sign * dx);

                Cell * cell = mapCell(map, tx, ty);

                if (cell == nullptr)
                {
                    continue;
                }

                queries++;

                if (hasLineOfSight(map, x, y, sightHeight(unit), tx, ty, 0))
                {
                    cell->feature |= 1U;
                }
            }
        }

        if (binary::parity((x + dx)) != 0)
        {
            last--;
        }
        else
        {
            first++;
        }
    }

    return queries;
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
