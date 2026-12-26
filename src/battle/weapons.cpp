#include "fl/battle/weapons.hpp"
#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/buffer.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/session.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace weapons_rules
{

constexpr unsigned minimumRange = 0x20U;
constexpr int shortRange = 12;
constexpr unsigned classMask = 0xe0000000U;
constexpr int indirectClass = 0x20000000;
constexpr unsigned visible = 128U;
constexpr int threatCap = 50;
constexpr int unitWeight = 25;
constexpr unsigned inactiveMask = 0x300010U;
constexpr int objectiveWeight = 50;
constexpr unsigned bankRestricted = 0x20000000U;
constexpr unsigned indirect = 0x80U;
constexpr unsigned antiAir = 0x10U;
constexpr int fixedRangeWeapon = 1052;

} // namespace weapons_rules

/* The mount index in a loadout and the channel in its SET are independent. Keep the
   choices shared by the editor and slot reader. */
const Mount * mountOptions(int key, int slot)
{
    static const std::array<MountOption, 4> missiles = {
        {{.key = 1003, .page = 0}, {.key = 1072, .page = 0}, {.key = 1069, .page = 0}, {}},
    };
    static const std::array<MountOption, 6> scout = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1048, .page = 3569},
            {},
        },
    };
    static const std::array<MountOption, 4> fists = {
        {
            {.key = 1037, .page = 3578},
            {.key = 1014, .page = 3566},
            {.key = 1051, .page = 3565},
            {},
        },
    };
    static const std::array<MountOption, 4> warlordFists = {
        {
            {.key = 1014, .page = 3566},
            {.key = 1051, .page = 3565},
            {.key = 1037, .page = 3578},
            {},
        },
    };
    static const std::array<MountOption, 11> reaver = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1068, .page = 3567},
            {.key = 1053, .page = 3567},
            {.key = 1036, .page = 3573},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1041, .page = 3572},
            {.key = 1023, .page = 3571},
            {.key = 1048, .page = 3569},
            {},
        },
    };
    static const std::array<MountOption, 15> warlord = {
        {
            {.key = 1070, .page = 3574},
            {.key = 1045, .page = 3570},
            {.key = 1068, .page = 3567},
            {.key = 1053, .page = 3567},
            {.key = 1036, .page = 3573},
            {.key = 1067, .page = 3573},
            {.key = 1031, .page = 3572},
            {.key = 1041, .page = 3572},
            {.key = 1023, .page = 3571},
            {.key = 1049, .page = 3569},
            {.key = 1050, .page = 3569},
            {.key = 1003, .page = 3576},
            {.key = 1069, .page = 3568},
            {.key = 1071, .page = 3577},
            {},
        },
    };
    static const std::array<MountOption, 4> great = {
        {
            {.key = 1054, .page = 3558},
            {.key = 1040, .page = 3557},
            {.key = 1024, .page = 3557},
            {},
        },
    };
    static const std::array<MountOption, 4> slasher = {
        {
            {.key = 1015, .page = 3553},
            {.key = 1062, .page = 3551},
            {.key = 1020, .page = 3552},
            {},
        },
    };
    struct MountLayout
    {
        int chassis{};
        std::array<Mount, 4> mounts{};
    };
    static const auto layouts = std::to_array<MountLayout>({
        {
            .chassis = 1106,
            .mounts = {{{.x = 112, .y = 100, .initial = 1003, .channel = -1, .classes = 0x80000, .options = missiles}}},
        },
        {
            .chassis = 1500,
            .mounts =
                {
                    {
                        {.x = 52, .y = 170, .initial = 1067, .channel = 2, .classes = 0x50000, .options = scout},
                        {.x = 172, .y = 200, .initial = 1067, .channel = 3, .classes = 0x50000, .options = scout},
                    },
                },
        },
        {
            .chassis = 1502,
            .mounts =
                {
                    {
                        {.x = 172, .y = 200, .initial = 1036, .channel = 3, .classes = 0x50000, .options = reaver},
                        {.x = 52, .y = 170, .initial = 1014, .channel = 2, .classes = 0x20000, .options = fists},
                        {.x = 112, .y = 100, .initial = 1045, .channel = 4, .classes = 0x190000, .options = reaver},
                    },
                },
        },
        {
            .chassis = 1504,
            .mounts =
                {
                    {
                        {.x = 172, .y = 170, .initial = 1036, .channel = 3, .classes = 0x50000, .options = warlord},
                        {.x = 52, .y = 200, .initial = 1014, .channel = 2, .classes = 0x20000, .options = warlordFists},
                        {.x = 172, .y = 110, .initial = 1045, .channel = 5, .classes = 0x110000, .options = warlord},
                        {.x = 52, .y = 140, .initial = 1069, .channel = 4, .classes = 0x80000, .options = warlord},
                    },
                },
        },
        {
            .chassis = 3502,
            .mounts = {{{.x = 112, .y = 100, .initial = 1040, .channel = 6, .classes = 0x20000, .options = great}}},
        },
        {
            .chassis = 3504,
            .mounts = {{{.x = 172, .y = 200, .initial = 1062, .channel = 5, .classes = 0x50000, .options = slasher}}},
        },
    });

    if (static_cast<unsigned>(slot) >= 4)
    {
        return nullptr;
    }

    for (const auto & layout : layouts)
    {
        if (layout.chassis != key)
        {
            continue;
        }

        const Mount * mount = &layout.mounts.at(slot);
        return !mount->options.empty() ? mount : nullptr;
    }

    return nullptr;
}

namespace
{

const MountOption * choice(const UnitType * unitType, int slot, const Weapon * gun, int * channel)
{
    if ((gun == nullptr) || ((unitType->flags & unit_type_flag::configurable) == 0U) || (slot < 0) ||
        std::cmp_greater_equal(slot, unitType->count) || (unitType->weapons.at(slot) != -1))
    {
        return nullptr;
    }

    /* Deathstrike has no first weapon. Compact selectable slots so its second bank uses editor
       button zero. */
    int button = 0;

    for (int i = 0; i < slot; i++)
    {
        button += static_cast<int>(unitType->weapons.at(i) == -1);
    }

    const Mount * mount = mountOptions(unitType->key, button);

    if ((mount == nullptr) || ((gun->flags & mount->classes) == 0U))
    {
        return nullptr;
    }

    *channel = mount->channel;

    for (const auto & option : mount->options)
    {
        if (option.key == 0)
        {
            break;
        }

        if (option.key == gun->key)
        {
            return &option;
        }
    }

    return nullptr;
}

} // namespace

bool mountWeapon(const Catalog * catalog, Unit * unit, int slot, int key)
{
    int channel{};
    const Weapon * gun = findWeapon(catalog, key);
    const MountOption * option = choice(unit->unitType, slot, gun, &channel);

    if (option == nullptr)
    {
        return false;
    }

    if (channel < 0)
    {
        unit->replacement = gun;
    }
    else
    {
        unit->mounted.at(slot) = gun;
        unit->pages.at(channel) = static_cast<int16_t>(option->page);
    }

    return true;
}

bool validMounts(const Unit * unit)
{
    const UnitType * unitType = unit->unitType;

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (unit->quantity.at(i) != unitType->first.at(i))
        {
            return false;
        }

        if (unitType->weapons.at(i) != -1)
        {
            if (unit->mounted.at(i) != unitType->weapon.at(i))
            {
                return false;
            }

            continue;
        }

        if (unit->mounted.at(i) == nullptr)
        {
            return false;
        }

        int channel{};
        const MountOption * option = choice(unitType, i, unit->mounted.at(i), &channel);

        if ((option == nullptr) || (channel < 0) || (unit->pages.at(channel) != option->page))
        {
            return false;
        }
    }

    return true;
}

const Weapon * unitWeapon(const Unit * unit, int slot)
{
    const UnitType * unitType = unit->unitType;

    if ((slot < 0) || std::cmp_greater_equal(slot, unitType->count) || (unitType->weapons.at(slot) == -2))
    {
        return nullptr;
    }

    if ((unit->flags & unit_flag::titan) != 0U)
    {
        return unit->mounted.at(slot);
    }

    return unitType->weapons.at(slot) == -1 ? unit->replacement : unitType->weapon.at(slot);
}

namespace
{

bool disabled(const Unit * unit, int slot)
{
    return ((unit->flags & unit_flag::shielded) != 0U) && ((unit->disabled_slots & binary::bit(slot)) != 0U);
}

} // namespace

/* Deployment and AI use all banks, capped at twelve tiles. */
void weaponBounds(const Unit * unit, int * maximum, int * minimum)
{
    *minimum = *maximum = 0;

    for (int i = 0; std::cmp_less(i, unit->unitType->count); i++)
    {
        if (disabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        *maximum = std::max<int>(weapon->range, *maximum);

        if ((weapon->flags & weapons_rules::minimumRange) != 0U)
        {
            *minimum = weapon->range / 4;
        }
    }

    *maximum = std::min(*maximum, weapons_rules::shortRange);
}

storage::Buffer<uint8_t> createSight(int width, int height)
{
    if ((width < 1) || (height <= map_limits::rowBias))
    {
        return {};
    }

    return storage::Buffer<uint8_t>{static_cast<size_t>(width) * height};
}

/* Unlike the sparse deployment fan, the AI scans every perimeter column,
   including both copies of the apex. The weighted scan omits indirect-only
   mounts. Targeting includes them, and leaves the visited bit set. */
namespace
{

void denseSight(const Map * map, const Unit * unit, Position position, bool weighted, uint8_t * field)
{
    int radius = 0;
    int skip = 0;

    for (int i = 0; std::cmp_less(i, unit->unitType->count); i++)
    {
        if (disabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        if (weighted && ((weapon->flags & weapons_rules::classMask) == weapons_rules::indirectClass))
        {
            continue;
        }

        radius = std::max<int>(weapon->range, radius);

        if ((weapon->flags & weapons_rules::minimumRange) != 0U)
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
int visibleThreat(const Session * session, int side, const uint8_t * field)
{
    const std::span cells{field, static_cast<size_t>(session->map.width) * session->map.height};
    int count = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * other = &session->units.at(i);
        const Position position = other->position;

        if ((session->faction.at(side) == session->faction.at(other->side)) || ((other->flags & unit_flag::inactive) != 0U) ||
            (position.y < 0))
        {
            continue;
        }

        if (binary::masked(storage::at(cells, (position.x * session->map.height) + position.y + map_limits::rowBias),
                           weapons_rules::visible) != 0)
        {
            count++;
        }

        if ((other->unitType->flags & unit_type_flag::wide) != 0U)
        {
            const unsigned mask = other->unitType->facing.at(board::heading(position.facing));

            for (int d = 0; d < board::directions; d++)
            {
                if ((mask & binary::bit(d)) == 0U)
                {
                    continue;
                }

                const int x = position.x + step_x.at(d);
                const int y = position.y + step_y.at(binary::parity(position.x)).at(d);

                if ((mapCell(&session->map, x, y) != nullptr) &&
                    (binary::masked(storage::at(cells, (x * session->map.height) + y + map_limits::rowBias),
                                    weapons_rules::visible) != 0))
                {
                    count++;
                }
            }
        }

        if (count >= 2)
        {
            return weapons_rules::threatCap;
        }
    }

    return weapons_rules::unitWeight * count;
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

/* Use compact tactical company indices even for a sparse Quick Battle roster. A lone
   company D becomes the first company. Empty headers count. */
namespace
{

int firstCompany(const Session * session, int side)
{
    if (((session->flags & match_flag::quickBattle) != 0) && !session->restored && isHuman(*session, side))
    {
        for (int i = 0; i < 4; i++)
        {
            if ((session->roster.at(side).mask & binary::bit(i)) != 0U)
            {
                return i;
            }
        }
    }

    return 0;
}

} // namespace

void enemySight(const Session * session, int viewer, uint8_t * field)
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

        if (session->faction.at(viewer) == session->faction.at(side))
        {
            continue;
        }

        int limit = first;
        const int company = firstCompany(session, side);

        while ((limit < i) &&
               std::cmp_equal(session->detachmentCompany.at(side).at(session->units.at(limit).detachment), company))
        {
            limit++;
        }

        for (int j = 0; j < session->companies.at(side); j++)
        {
            accumulateUnitSight(&session->map, &session->units.at(first), limit - first, field);
        }
    }
}

int fieldPressure(const Session * session, int viewer, const uint8_t * field)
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
        if ((unit->side != viewer) || ((unit->flags & weapons_rules::inactiveMask) != 0U) ||
            std::cmp_not_equal(session->detachmentCompany.at(viewer).at(unit->detachment), company))
        {
            continue;
        }

        const Position position = unit->position;

        if (mapCell(&session->map, position.x, position.y) == nullptr)
        {
            continue;
        }

        sum += storage::at(cells, (position.x * session->map.height) + position.y + map_limits::rowBias);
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
            sum += session->faction.at(owner) == session->faction.at(viewer) ? -weapons_rules::objectiveWeight
                                                                             : weapons_rules::objectiveWeight;
        }
    }

    return sum;
}

/* The third bank selects just one of a pair of mounts. */
namespace
{

bool limits(const Unit * unit, int bank, WeaponProfile * profile)
{
    const UnitType * unitType = unit->unitType;
    const std::array<int, 4> first = {{0, unitType->split, unitType->mount.front(), unitType->mount.at(1)}};
    int start = first.at(bank);
    int end = unitType->count;

    if ((bank != 0) && (start <= 0))
    {
        return false;
    }

    if ((bank == 0) && (unitType->split != 0))
    {
        end = unitType->split;
    }

    if (bank == 1)
    {
        if (unitType->mount.front() != 0)
        {
            end = unitType->mount.front();
        }
        else if (unitType->mount.at(1) != 0)
        {
            end = unitType->mount.at(1);
        }
    }

    if (bank == 2)
    {
        if ((unit->flags & weapons_rules::bankRestricted) != 0U)
        {
            start++;
        }

        end = start + 1;
    }

    if ((start >= end) || std::cmp_greater(end, unitType->count))
    {
        return false;
    }

    profile->first = start;
    profile->end = end;
    return true;
}

} // namespace

WeaponProfile weaponProfile(const Unit * unit, int * bank)
{
    WeaponProfile profile = {.end = -1};

    if ((binary::masked(unit->uses, weapon_bank::all) == 0) || (static_cast<unsigned>(*bank) >= 4))
    {
        return profile;
    }

    while (weapon_bank::value(unit->uses, *bank) == 0)
    {
        *bank = (*bank + 1) % 4;
    }

    if (!limits(unit, *bank, &profile))
    {
        return profile;
    }

    for (int i = profile.first; i < profile.end; i++)
    {
        if (disabled(unit, i))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            break;
        }

        profile.maximum = std::max<int>(weapon->range, profile.maximum);

        if (((weapon->flags & weapons_rules::classMask) == weapons_rules::indirectClass) ||
            ((weapon->flags & weapons_rules::indirect) != 0U))
        {
            profile.indirect = true;
        }

        if ((weapon->flags & weapons_rules::antiAir) != 0U)
        {
            profile.anti_air = true;
        }

        if ((weapon->flags & weapons_rules::minimumRange) != 0U)
        {
            profile.minimum = weapon->key == weapons_rules::fixedRangeWeapon ? weapons_rules::shortRange : weapon->range / 4;
        }
    }

    return profile;
}

/* The overlay tests direct visibility at maximum range, even for indirect weapons with a
   minimum. Both sweeps include the center column. */
int plotRange(Map * map, const Unit * unit, int * bank)
{
    const WeaponProfile profile = weaponProfile(unit, bank);
    const int x = unit->position.x;
    const int y = unit->position.y;
    int first = y - profile.maximum;
    int last = y + profile.maximum;
    int queries = 0;

    for (int i = 0; i < map->width * map->height; i++)
    {
        map->cells.at(i).feature &= ~3U;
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

                if (mapCell(map, tx, ty) == nullptr)
                {
                    continue;
                }

                queries++;

                if (lineOfSight(map, x, y, sightHeight(*unit), tx, ty, 0))
                {
                    map->cells.at((tx * map->height) + ty + map_limits::rowBias).feature |= 1U;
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
