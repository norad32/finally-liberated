#include "battle/damage.hpp"
#include "battle/combat_rules.hpp"
#include "battle/force_field.hpp"
#include "battle/geometry.hpp"
#include "battle/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/timing.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include "fl/ui/unit_view.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace
{

constexpr int lastRearHeading = 5;
constexpr int armourBase = 75;
constexpr int armourSpread = 51;
constexpr int specialGun = 1026;
constexpr int mountCount = 6;
constexpr unsigned shieldMask = 0x8400U;
constexpr int channels = 8;
constexpr int leakCycles = 100;
constexpr int smokeSpread = 9;
constexpr int smokeBias = 5;

} // namespace

namespace
{

void varyOffset(Dice dice, int heading, int & x, int & y)
{
    static const std::array<const char *, 16> sites = {
        {
            "vary_offset:1",
            "vary_offset:2",
            "vary_offset:3",
            "vary_offset:4",
            "vary_offset:5",
            "vary_offset:6",
            "vary_offset:7",
            "vary_offset:8",
            "vary_offset:9",
            "vary_offset:10",
            "vary_offset:11",
            "vary_offset:12",
            "vary_offset:13",
            "vary_offset:14",
            "vary_offset:15",
            "vary_offset:16",
        },
    };

    if (x == 0)
    {
        x = 1;
    }

    if (y == 0)
    {
        y = 1;
    }

    const int n = dice.roll(sites.at(size_t{2} * heading));
    const int sign = (binary::parity(dice.roll(sites.at((2 * heading) + 1))) != 0) ? -1 : 1;

    if (binary::parity(heading) != 0)
    {
        x -= n % x;

        if (heading < 4)
        {
            x = -x;
        }
    }
    else if (binary::masked(heading, 2U) != 0)
    {
        y = (y - (n % y)) * sign;

        if (heading == 2)
        {
            x = -x;
        }
    }
    else
    {
        x = (n % x) * sign;
    }

    if ((heading >= 3) && (heading <= lastRearHeading))
    {
        y = -y;
    }
}

int rollArmour(Dice dice, const Unit * attacker, const Unit * target, combat::Point & point)
{
    const int heading = combat::relativeHeading(attacker, target);
    const int hit = 1 + (dice.roll("roll_armor:1") % 5);
    int row = 0;

    while ((row < 3) && (hit > static_cast<int8_t>(target->unitType->armour.at(row).at(1))))
    {
        row++;
    }

    constexpr size_t armourValues = 6;
    const auto fields = std::span{target->unitType->armour.at(row)}.last(armourValues);
    Reader reader = {.p = fields.data(), .left = fields.size(), .failed = false};
    const int u = static_cast<int16_t>(word(&reader));
    const int v = static_cast<int16_t>(word(&reader));
    const int z = static_cast<int16_t>(word(&reader));
    const int facing = board::heading(unitFrame(target));
    combat::Point offset = combat::project(facing, {.x = u, .y = v});

    if (binary::masked(facing, 3U) == 2)
    {
        varyOffset(dice, heading, offset.y, offset.x);
    }
    else
    {
        varyOffset(dice, heading, offset.x, offset.y);
    }

    point.x += offset.x;
    point.y += offset.y - z;
    return (armourBase + (dice.roll("roll_armor:2") % armourSpread)) * combat::protection(target->unitType, row, heading) /
           board::percent;
}

} // namespace

/* The impact test and the later projectile callback each test the field. The original
   negates the draw before taking the remainder, so only zero fails, and an intact Kustom
   field is never spent. */
bool combat_effects::shieldHit(Game * game, Unit * unit, const Weapon * weapon, bool apply)
{
    if (unit->shields_down >= unit->capacity)
    {
        return false;
    }

    if (unit->unitType->shield_mode == 4)
    {
        if (Dice{game->rng}.roll(apply ? "shield_hit:1" : "shield_hit:2") == 0)
        {
            return false;
        }
    }
    else if (apply)
    {
        if (weapon->key == specialGun)
        {
            unit->shields_down = unit->capacity;
        }
        else
        {
            unit->shields_down++;
        }
    }

    if (apply)
    {
        int16_t * loss = &game->session.armies.at(unit->side).losses.at(unit->detachment);
        *loss = chargeLoss(*loss, unit, 1);
        // The sheet's thousands digit selects the flash, independently of regeneration.
        constexpr int orkBank = 3;
        const int bank = ((unit->unitType->key / 1000) % 10 == orkBank) ? 1 : 0;
        game->session.battle->shields.push_back(ShieldFlash{.unitIndex = game->session.unitIndex(unit), .bank = bank});
    }

    return true;
}

combat::ImpactResult combat::impact(Game & game, const Unit * attacker, Unit * target, const Weapon * weapon, Point & point)
{
    if ((attacker != nullptr) && game.session.battle->fields && ((target->flags & unit_flag::titan) == 0U))
    {
        const Map * map = &game.session.map;
        Position start = attacker->position;
        const Position end = target->position;
        const int dir = tileDirection(start.x, start.y, end.x, end.y, 0);

        for (int i = 0; (i < mountCount) && combat::coveredByField(map, start); i++)
        {
            start = board::adjacent(start, dir);
        }

        Point field{.x = end.x, .y = end.y};
        const bool indirect = (weapon->flags & weapon_flag::indirectClass) != 0U;
        const bool hit = indirect ? combat::coveredByField(map, end)
                                  : traceField(map, start.x, start.y, end.x, end.y, &field.x, &field.y, true);

        if (hit && ((Dice{game.rng}.roll(indirect ? "resolve_impact:1" : "resolve_impact:2") % 3) != 0))
        {
            point = field;
            return ImpactResult::Deflected;
        }
    }

    const int armour = rollArmour(Dice{game.rng}, attacker, target, point);

    if (((target->flags & shieldMask) == unit_flag::shielded) && combat_effects::shieldHit(&game, target, weapon, false))
    {
        return ImpactResult::Intercepted;
    }

    return armour > weapon->penetration ? ImpactResult::Stopped : ImpactResult::Penetrated;
}

namespace
{

void damageChannel(Session & session, Unit & target, unsigned channel)
{
    target.damaged_channels |= binary::bit(channel);
    // A permanent critical has its own attached burst, independent of the
    // longer smoke plume at the original point of impact.
    session.battle->leaks.push_back(HullSmoke{
        .unitIndex = session.unitIndex(&target),
        .cycles = combat_rules::smokeCycles,
        .channel = static_cast<int>(channel),
        .bursting = true,
    });
}

void disableWeapon(Session & session, Unit & target, int mount, bool permanent, unsigned channel)
{
    if ((mount < 0) || std::cmp_greater_equal(mount, target.unitType->count))
    {
        return;
    }

    const Weapon * gun = unitWeapon(&target, mount);
    unsigned mask = binary::bit(mount);

    if ((gun != nullptr) && (gun->key == specialGun))
    {
        mask |= mask << 1U;
    }

    target.disabled_slots |= mask;

    if (!permanent)
    {
        return;
    }

    target.marked_slots |= mask;

    if (channel >= channels)
    {
        return;
    }

    damageChannel(session, target, channel);
    // Refresh the damaged channel with the next idle step, preserving
    // the time left on the current one.
    const int dir = board::heading(target.position.facing);
    const int length = target.timing->idleCount.at(dir);

    UnitView & unitView = session.viewOf(target);

    if ((unitView.pose_delay.at(4) > 0) && (length > 1))
    {
        unitView.pose_frame.at(4) = (unitView.pose_frame.at(4) + 1) % length;
    }
}

bool resolveCritical(Session & session, Dice dice, Unit * target)
{
    int index = 1 + (dice.roll("critical_hit:2") % board::dieSides);
    index += dice.roll("critical_hit:3") % board::dieSides;
    const uint32_t entry = target->unitType->damage.at(index);
    const bool permanent = (entry & 0xff00U) != 0;
    const int mount = binary::signExtend(static_cast<uint8_t>(entry >> 16U));
    const unsigned channel = entry >> 24U;

    switch (entry & UINT8_MAX)
    {
        case 1:
            if (permanent)
            {
                target->marked_slots |= drive_flag::destroyed;

                if ((mount != 0) && (channel < channels))
                {
                    damageChannel(session, *target, channel);
                }
            }

            target->disabled_slots |= drive_flag::destroyed;
            break;

        case 2:
            disableWeapon(session, *target, mount, permanent, channel);
            break;

        case 3:
            if (permanent)
            {
                target->damage = target->unitType->limit;
                return false;
            }

            target->disabled_slots |= drive_flag::damaged;
            break;

        case 4:
            break;

        default:
            if (std::cmp_greater_equal(++target->damage, target->unitType->limit))
            {
                return false;
            }
    }

    return true;
}

void addSmoke(Session & session, CosmeticRandom random, const Unit & target)
{
    const unsigned offset = target.unitType->damage.front();
    HullSmoke smoke = {
        .unitIndex = session.unitIndex(&target),
        .depth = static_cast<int>(offset >> binary::highByteShift),
        .cycles = leakCycles,
    };
    smoke.dy = static_cast<int8_t>(offset >> binary::wordBits) + (random.draw("critical_hit:1") % smokeSpread) - 4;
    /* The one-pixel offset forces a refresh of the first channel. */
    smoke.dx = static_cast<int8_t>(offset >> binary::byteBits) + (random.draw("critical_hit:2") % smokeSpread) - smokeBias;
    session.battle->leaks.push_back(smoke);
}

} // namespace

bool combat::absorbDamage(Game & game, Unit * target, int damage)
{
    if ((target->flags & unit_flag::shielded) == 0U)
    {
        return false;
    }

    target->damage += damage;

    if (std::cmp_greater_equal(target->damage, target->unitType->limit))
    {
        return false;
    }

    if (damage != 0)
    {
        addSmoke(game.session, CosmeticRandom{game.rng}, *target);
    }

    const Dice dice{game.rng};

    if (((target->unitType->flags & unit_type_flag::criticalTable) != 0U) &&
        ((dice.roll("critical_hit:1") % 3 == 0) || (damage == 0)) && !resolveCritical(game.session, dice, target))
    {
        return false;
    }

    int16_t * loss = &game.session.armies.at(target->side).losses.at(target->detachment);
    *loss = chargeLoss(*loss, target, 2);
    return true;
}
