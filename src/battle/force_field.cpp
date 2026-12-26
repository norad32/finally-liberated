#include "battle/force_field.hpp"
#include "battle/geometry.hpp"
#include "fl/battle.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"

namespace combat_rules
{

constexpr unsigned fieldBit = 8U;
constexpr int fieldUnit = 3120;

} // namespace combat_rules

/* Each Dragster covers the four cardinal neighbors and their eight neighbors. The centers
   can be outside the playable grid. */
void rebuildFields(Session * session)
{
    Map * map = &session->map;

    for (int i = 0; i < map->width * map->height; i++)
    {
        map->cells.at(i).feature &= ~combat_rules::fieldBit;
    }

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        if ((unit->unitType->key != combat_rules::fieldUnit) || ((unit->flags & unit_flag::destroyed) != 0U))
        {
            continue;
        }

        for (int d = 0; d < board::directions; d += 2)
        {
            const Position center = combat::adjacent(unit->position, d);

            for (int j = 0; j <= board::directions; j++)
            {
                const Position position = j == 8 ? center : combat::adjacent(center, j);

                if (mapCell(map, position.x, position.y) != nullptr)
                {
                    map->cells.at((position.x * map->height) + position.y + map_limits::rowBias).feature |=
                        combat_rules::fieldBit;
                }
            }
        }
    }
}

bool combat::coveredByField(const Map * map, Position position)
{
    const Cell * cell = mapCell(map, position.x, position.y);
    return (cell != nullptr) && (binary::masked(cell->feature, combat_rules::fieldBit) != 0);
}

int combat::fieldSource(const Session * session, Position position)
{
    for (int d = 0; d < board::directions; d += 2)
    {
        const Position center = combat::adjacent(position, d);

        for (int j = 0; j < board::directions; j++)
        {
            const Position q = combat::adjacent(center, j);

            for (int i = 0; i < session->count; i++)
            {
                const Unit * unit = &session->units.at(i);

                if (((unit->flags & unit_flag::destroyed) == 0U) && (unit->unitType->key == combat_rules::fieldUnit) &&
                    (unit->position.x == q.x) && (unit->position.y == q.y))
                {
                    return i;
                }
            }
        }
    }

    return -1;
}
