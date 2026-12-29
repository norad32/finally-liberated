#include "battle/combat/deflector_shield.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"

namespace
{

constexpr unsigned deflectorShieldBit = 8U;

} // namespace

/* Each Dragster covers the four cardinal neighbours and their eight neighbours. The centres
   can be outside the playable grid. */
void rebuildDeflectorShields(Battlefield & battlefield)
{
    Map & map = battlefield.map;

    for (int i = 0; i < map.width * map.height; i++)
    {
        map.tiles.at(i).feature &= ~deflectorShieldBit;
    }

    for (const Unit & unit : battlefield.allUnits())
    {
        if ((unit.unitType->key != unit_key::dragster) || unit.isDestroyed())
        {
            continue;
        }

        for (int d = 0; d < board::directions; d += 2)
        {
            const Position centre = board::adjacent(unit.position, d);

            for (int j = 0; j <= board::directions; j++)
            {
                const Position position = j == 8 ? centre : board::adjacent(centre, j);

                if (Tile * tile = mapTile(map, position.x, position.y))
                {
                    tile->feature |= deflectorShieldBit;
                }
            }
        }
    }
}

bool combat::coveredByDeflectorShield(const Map & map, Position position)
{
    const Tile * tile = mapTile(map, position.x, position.y);
    return (tile != nullptr) && (binary::masked(tile->feature, deflectorShieldBit) != 0);
}

int combat::deflectorShieldSource(const Battlefield & battlefield, Position position, int fallback)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        const Position centre = board::adjacent(position, d);

        for (int j = 0; j < board::directions; j++)
        {
            const Position q = board::adjacent(centre, j);

            for (int i = 0; i < battlefield.count; i++)
            {
                const Unit & unit = battlefield.units.at(i);

                if (!unit.isDestroyed() && (unit.unitType->key == unit_key::dragster) && (unit.position.x == q.x) &&
                    (unit.position.y == q.y))
                {
                    return i;
                }
            }
        }
    }

    return fallback;
}
