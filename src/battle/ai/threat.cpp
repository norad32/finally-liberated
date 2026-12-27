#include "battle/ai/threat.hpp"
#include "battle/map/sight.hpp"
#include "battle/units/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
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

namespace
{

constexpr int threatCap = 50;
constexpr int unitWeight = 25;
constexpr unsigned inactiveMask = unit_flag::inactive | unit_flag::retreating;
constexpr int objectiveWeight = 50;

} // namespace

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
void denseSight(const Map & map, const Unit & unit, Position position, bool weighted, uint8_t * threats)
{
    int radius = 0;
    int skip = 0;

    for (int i = 0; std::cmp_less(i, unit.unitType->count); i++)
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

    const int cost = weighted ? unit.unitType->price : 0;
    int row = position.y - radius;
    int span = 0;

    while ((span == 0) || (row < position.y))
    {
        sightRay(map, position.x, position.y, position.x + span, row, cost, skip, threats);
        sightRay(map, position.x, position.y, position.x - span, row, cost, skip, threats);
        row += static_cast<int>(binary::parity((position.x + span)) == 0);
        span++;
    }

    for (; span > 0; span--)
    {
        sightRay(map, position.x, position.y, position.x + span, row, cost, skip, threats);
        sightRay(map, position.x, position.y, position.x - span, row, cost, skip, threats);
        row += static_cast<int>(binary::parity((position.x + span)) == 0);
    }

    sightRay(map, position.x, position.y, position.x, row, cost, skip, threats);
}

} // namespace

void targetSight(const Map & map, const Unit & unit, Position target, uint8_t * threats)
{
    denseSight(map, unit, target, false, threats);
}

/* Count visible occupied cells, including a large vehicle's secondary cells. The bonus
   saturates after the second cell. */
int threatInLineOfSight(const Battlefield & battlefield, int side, const uint8_t * threats)
{
    const std::span cells{threats, static_cast<size_t>(battlefield.map.width) * battlefield.map.height};
    int count = 0;

    for (const Unit & other : battlefield.allUnits())
    {
        const Position position = other.position;

        if (!hostile(battlefield, side, other.side) || !other.isActive() || (position.y < 0))
        {
            continue;
        }

        if (binary::masked(storage::at(cells, cellIndex(battlefield.map, position.x, position.y)), board::inLineOfSight) != 0)
        {
            count++;
        }

        forEachExtraTile(
            *other.unitType,
            position,
            [&](Position tile)
            {
                if ((mapCell(battlefield.map, tile.x, tile.y) != nullptr) &&
                    (binary::masked(storage::at(cells, cellIndex(battlefield.map, tile.x, tile.y)), board::inLineOfSight) != 0))
                {
                    count++;
                }
            });

        if (count >= 2)
        {
            return threatCap;
        }
    }

    return unitWeight * count;
}

void accumulateUnitSight(const Map & map, const Unit & units, int count, uint8_t * threats)
{
    const std::span cells{threats, static_cast<size_t>(map.width) * map.height};

    for (const auto & unit : std::span{&units, static_cast<size_t>(count)})
    {
        /* Dead units leave the active list, but their native slots remain addressable until the
           session ends. */
        if (unit.isDestroyed())
        {
            continue;
        }

        denseSight(map, unit, unit.position, true, threats);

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
int firstCompany(const Battlefield & battlefield, int side)
{
    if (((battlefield.flags & session_flag::quickBattle) != 0) && !battlefield.restored && isHuman(battlefield, side))
    {
        for (int i = 0; i < 4; i++)
        {
            if ((battlefield.armies.at(side).roster.mask & binary::bit(i)) != 0U)
            {
                return i;
            }
        }
    }

    return 0;
}

} // namespace

void enemySight(const Battlefield & battlefield, int viewer, uint8_t * threats)
{
    memset(threats, 0, static_cast<size_t>(battlefield.map.width) * battlefield.map.height);

    for (int i = 0; i < battlefield.count;)
    {
        const int first = i;
        const int side = battlefield.units.at(first).side;

        i++;

        while ((i < battlefield.count) && (battlefield.units.at(i).side == side))
        {
            i++;
        }

        if (!hostile(battlefield, viewer, side))
        {
            continue;
        }

        int limit = first;
        const int company = firstCompany(battlefield, side);

        while ((limit < i) &&
               std::cmp_equal(battlefield.armies.at(side).company.at(battlefield.units.at(limit).detachment), company))
        {
            limit++;
        }

        for (int j = 0; j < battlefield.armies.at(side).companies; j++)
        {
            accumulateUnitSight(battlefield.map, battlefield.units.at(first), limit - first, threats);
        }
    }
}

int threatPressure(const Battlefield & battlefield, int viewer, const uint8_t * threats)
{
    const std::span cells{threats, static_cast<size_t>(battlefield.map.width) * battlefield.map.height};
    int sum = 0;
    int count = 0;
    const int company = firstCompany(battlefield, viewer);

    for (const Unit & unit : battlefield.allUnits())
    {
        /* The original average counts the first company repeatedly. Repetition cancels out, and
           later companies never contribute. */
        if ((unit.side != viewer) || ((unit.flags & inactiveMask) != 0U) ||
            std::cmp_not_equal(battlefield.armies.at(viewer).company.at(unit.detachment), company))
        {
            continue;
        }

        const Position position = unit.position;

        if (mapCell(battlefield.map, position.x, position.y) == nullptr)
        {
            continue;
        }

        sum += storage::at(cells, cellIndex(battlefield.map, position.x, position.y));
        count++;
    }

    if (count != 0)
    {
        sum /= count;
    }

    for (unsigned i = 0; i < battleRegion(battlefield)->objectiveCount; i++)
    {
        const int owner = battlefield.objectiveOwner.at(i);

        if (owner >= 0)
        {
            sum += hostile(battlefield, owner, viewer) ? objectiveWeight : -objectiveWeight;
        }
    }

    return sum;
}
