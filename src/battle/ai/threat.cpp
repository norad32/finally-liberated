#include "battle/ai/threat.hpp"
#include "battle/map/sight.hpp"
#include "battle/units/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/buffer.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace threat_rules
{

constexpr int threatCap = 50;
constexpr int unitWeight = 25;
constexpr unsigned inactiveMask = unit_flag::inactive | unit_flag::retreating;
constexpr int objectiveWeight = 50;

} // namespace threat_rules

storage::Buffer<uint8_t> createSight(int width, int height)
{
    if ((width < 1) || (height <= map_limits::rowBias))
    {
        return {};
    }

    return storage::Buffer<uint8_t>{static_cast<size_t>(width) * height};
}

namespace
{

/* Unlike the sparse deployment fan, the AI scans every perimeter column,
   including both copies of the apex. The weighted scan omits indirect-only
   mounts. Targeting includes them, and leaves the visited bit set. */
void denseSight(const Map * map, const Unit * unit, Position position, bool weighted, uint8_t * field)
{
    int radius = 0;
    int skip = 0;

    for (int i = 0; std::cmp_less(i, unit->unitType->count); i++)
    {
        if (weaponDisabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        if (weighted && (weapon->effect() == WeaponEffect::AreaShot))
        {
            continue;
        }

        radius = std::max<int>(weapon->range, radius);

        if ((weapon->flags & weapon_flag::minimumRange) != 0U)
        {
            skip = weapon->range / 4;
        }
    }

    const int cost = weighted ? unit->unitType->price : 0;
    int row = position.y - radius;
    int span = 0;

    while ((span == 0) || (row < position.y))
    {
        sightRay(map, position.x, position.y, position.x + span, row, cost, skip, field);
        sightRay(map, position.x, position.y, position.x - span, row, cost, skip, field);
        row += static_cast<int>(binary::parity((position.x + span)) == 0);
        span++;
    }

    for (; span > 0; span--)
    {
        sightRay(map, position.x, position.y, position.x + span, row, cost, skip, field);
        sightRay(map, position.x, position.y, position.x - span, row, cost, skip, field);
        row += static_cast<int>(binary::parity((position.x + span)) == 0);
    }

    sightRay(map, position.x, position.y, position.x, row, cost, skip, field);
}

} // namespace

void targetSight(const Map * map, const Unit * unit, Position target, uint8_t * field)
{
    denseSight(map, unit, target, false, field);
}

/* Count visible occupied cells, including a large vehicle's secondary cells. The bonus
   saturates after the second cell. */
int visibleThreat(const MatchState * session, int side, const uint8_t * field)
{
    const std::span cells{field, static_cast<size_t>(session->map.width) * session->map.height};
    int count = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * other = &session->units.at(i);
        const Position position = other->position;

        if (!hostile(*session, side, other->side) || ((other->flags & unit_flag::inactive) != 0U) || (position.y < 0))
        {
            continue;
        }

        if (binary::masked(storage::at(cells, cellIndex(session->map, position.x, position.y)), board::visibleTile) != 0)
        {
            count++;
        }

        forEachExtraTile(
            *other->unitType,
            position,
            [&](Position tile)
            {
                if ((mapCell(&session->map, tile.x, tile.y) != nullptr) &&
                    (binary::masked(storage::at(cells, cellIndex(session->map, tile.x, tile.y)), board::visibleTile) != 0))
                {
                    count++;
                }
            });

        if (count >= 2)
        {
            return threat_rules::threatCap;
        }
    }

    return threat_rules::unitWeight * count;
}

void accumulateUnitSight(const Map * map, const Unit * units, int count, uint8_t * field)
{
    const std::span cells{field, static_cast<size_t>(map->width) * map->height};

    for (const auto & unit : std::span{units, static_cast<size_t>(count)})
    {
        /* Dead units leave the active list, but their native slots remain addressable until the
           session ends. */
        if ((unit.flags & unit_flag::destroyed) != 0U)
        {
            continue;
        }

        denseSight(map, &unit, unit.position, true, field);

        for (auto & cell : cells)
        {
            constexpr unsigned weightMask = 127U;
            cell &= weightMask;
        }
    }
}

namespace
{

/* Use compact tactical company indices even for a sparse Quick Battle roster. A lone
   company D becomes the first company. Empty headers count. */
int firstCompany(const MatchState * session, int side)
{
    if (((session->flags & match_flag::quickBattle) != 0) && !session->restored && isHuman(*session, side))
    {
        for (int i = 0; i < 4; i++)
        {
            if ((session->armies.at(side).roster.mask & binary::bit(i)) != 0U)
            {
                return i;
            }
        }
    }

    return 0;
}

} // namespace

void enemySight(const MatchState * session, int viewer, uint8_t * field)
{
    memset(field, 0, static_cast<size_t>(session->map.width) * session->map.height);

    for (int i = 0; i < session->count;)
    {
        const int first = i;
        const int side = session->units.at(first).side;

        i++;

        while ((i < session->count) && (session->units.at(i).side == side))
        {
            i++;
        }

        if (!hostile(*session, viewer, side))
        {
            continue;
        }

        int limit = first;
        const int company = firstCompany(session, side);

        while ((limit < i) && std::cmp_equal(session->armies.at(side).company.at(session->units.at(limit).detachment), company))
        {
            limit++;
        }

        for (int j = 0; j < session->armies.at(side).companies; j++)
        {
            accumulateUnitSight(&session->map, &session->units.at(first), limit - first, field);
        }
    }
}

int fieldPressure(const MatchState * session, int viewer, const uint8_t * field)
{
    const std::span cells{field, static_cast<size_t>(session->map.width) * session->map.height};
    int sum = 0;
    int count = 0;
    const int company = firstCompany(session, viewer);

    for (int i = 0; i < session->count; i++)
    {
        const Unit * unit = &session->units.at(i);

        /* The original average counts the first company repeatedly. Repetition cancels out, and
           later companies never contribute. */
        if ((unit->side != viewer) || ((unit->flags & threat_rules::inactiveMask) != 0U) ||
            std::cmp_not_equal(session->armies.at(viewer).company.at(unit->detachment), company))
        {
            continue;
        }

        const Position position = unit->position;

        if (mapCell(&session->map, position.x, position.y) == nullptr)
        {
            continue;
        }

        sum += storage::at(cells, cellIndex(session->map, position.x, position.y));
        count++;
    }

    if (count != 0)
    {
        sum /= count;
    }

    for (unsigned i = 0; i < battleRegion(session)->objective_count; i++)
    {
        const int owner = session->objective_owner.at(i);

        if (owner >= 0)
        {
            sum += hostile(*session, owner, viewer) ? threat_rules::objectiveWeight : -threat_rules::objectiveWeight;
        }
    }

    return sum;
}
