#include "battle/combat/damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/force_field.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/map/sight.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/unit_view.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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

int rollArmour(Dice dice, const Unit * attacker, const Unit & target, Pixel & point)
{
    const int heading = combat::relativeHeading(attacker, target);
    const int hit = 1 + (dice.roll("roll_armor:1") % 5);
    int row = 0;

    while ((row < 3) && (hit > static_cast<int8_t>(target.unitType->armour.at(row).at(1))))
    {
        row++;
    }

    constexpr size_t armourValues = 6;
    const auto fields = std::span{target.unitType->armour.at(row)}.last(armourValues);
    Reader reader = {.p = fields.data(), .left = fields.size(), .failed = false};
    const int u = static_cast<int16_t>(word(&reader));
    const int v = static_cast<int16_t>(word(&reader));
    const int z = static_cast<int16_t>(word(&reader));
    const int facing = board::heading(unitFrame(target));
    Pixel offset = combat::project(facing, {.x = u, .y = v});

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
    return (armourBase + (dice.roll("roll_armor:2") % armourSpread)) * combat::protection(*target.unitType, row, heading) /
           board::percent;
}

} // namespace

/* The impact test and the later projectile callback each test the field. The original
   negates the draw before taking the remainder, so only zero fails, and an intact Kustom
   field is never spent. */
bool combat::shieldHit(BattleGame & game, Unit & unit, const Weapon & weapon, bool apply)
{
    if (unit.shieldsDown >= unit.capacity)
    {
        return false;
    }

    if (unit.unitType->shield_mode == 4)
    {
        if (Dice{game.rng}.roll(apply ? "shield_hit:1" : "shield_hit:2") == 0)
        {
            return false;
        }
    }
    else if (apply)
    {
        if (weapon.key == specialGun)
        {
            unit.shieldsDown = unit.capacity;
        }
        else
        {
            unit.shieldsDown++;
        }
    }

    if (apply)
    {
        int16_t * loss = &game.battlefield.armies.at(unit.side).losses.at(unit.detachment);
        *loss = chargeLoss(*loss, unit, 1);
        game.events(battle_event::ShieldHeld{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return true;
}

combat::Impact combat::impact(BattleGame & game, const Unit * attacker, Unit & target, const Weapon & weapon, Pixel aim)
{
    if ((attacker != nullptr) && game.battlefield.battle->forceFields && !target.isTitan())
    {
        const Map & map = game.battlefield.map;
        Position start = attacker->position;
        const Position end = target.position;
        const int dir = tileDirection(start.x, start.y, end.x, end.y, 0);

        for (int i = 0; (i < mountCount) && combat::coveredByForceField(map, start); i++)
        {
            start = board::adjacent(start, dir);
        }

        const bool indirect = weapon.isIndirect();
        std::optional<Tile> field;

        if (!indirect)
        {
            field = traceField(map, start, end, true);
        }
        else if (combat::coveredByForceField(map, end))
        {
            field = Tile{.column = end.x, .row = end.y};
        }

        if (field && ((Dice{game.rng}.roll(indirect ? "resolve_impact:1" : "resolve_impact:2") % 3) != 0))
        {
            return {.result = ImpactResult::Deflected, .point = aim, .deflection = field};
        }
    }

    const int armour = rollArmour(Dice{game.rng}, attacker, target, aim);

    if (((target.flags & shieldMask) == unit_flag::shielded) && combat::shieldHit(game, target, weapon, false))
    {
        return {.result = ImpactResult::Intercepted, .point = aim};
    }

    return {.result = armour > weapon.penetration ? ImpactResult::Stopped : ImpactResult::Penetrated, .point = aim};
}

namespace
{

void damageChannel(const BattleGame & game, Unit & target, unsigned channel)
{
    target.damagedChannels |= binary::bit(channel);
    game.events(
        battle_event::PartDestroyed{.unitIndex = game.battlefield.unitIndex(target), .channel = static_cast<int>(channel)});
}

void disableWeapon(BattleGame & game, Unit & target, int mount, bool permanent, unsigned channel)
{
    if ((mount < 0) || std::cmp_greater_equal(mount, target.unitType->count))
    {
        return;
    }

    const Weapon * gun = unitWeapon(target, mount);
    unsigned mask = binary::bit(mount);

    if ((gun != nullptr) && (gun->key == specialGun))
    {
        mask |= mask << 1U;
    }

    target.disabledSlots |= mask;

    if (!permanent)
    {
        return;
    }

    target.markedSlots |= mask;

    if (channel >= channels)
    {
        return;
    }

    damageChannel(game, target, channel);
    // Refresh the damaged channel with the next idle step, preserving
    // the time left on the current one.
    const int dir = board::heading(target.position.facing);
    const int length = target.timing->idleCount.at(dir);

    UnitView & unitView = game.battlefield.viewOf(target);

    if ((unitView.poseDelay.at(board::leader) > 0) && (length > 1))
    {
        unitView.poseFrame.at(board::leader) = (unitView.poseFrame.at(board::leader) + 1) % length;
    }
}

bool resolveCritical(BattleGame & game, Dice dice, Unit & target)
{
    int index = 1 + (dice.roll("critical_hit:2") % board::dieSides);
    index += dice.roll("critical_hit:3") % board::dieSides;
    const uint32_t entry = target.unitType->damage.at(index);
    const bool permanent = (entry & 0xff00U) != 0;
    const int mount = binary::signExtend(static_cast<uint8_t>(entry >> 16U));
    const unsigned channel = entry >> 24U;

    switch (entry & UINT8_MAX)
    {
        case 1:
            if (permanent)
            {
                target.markedSlots |= drive_flag::destroyed;

                if ((mount != 0) && (channel < channels))
                {
                    damageChannel(game, target, channel);
                }
            }

            target.disabledSlots |= drive_flag::destroyed;
            break;

        case 2:
            disableWeapon(game, target, mount, permanent, channel);
            break;

        case 3:
            if (permanent)
            {
                target.damage = target.unitType->limit;
                return false;
            }

            target.disabledSlots |= drive_flag::damaged;
            break;

        case 4:
            break;

        default:
            if (std::cmp_greater_equal(++target.damage, target.unitType->limit))
            {
                return false;
            }
    }

    return true;
}

} // namespace

bool combat::absorbDamage(BattleGame & game, Unit & target, int damage)
{
    if ((target.flags & unit_flag::shielded) == 0U)
    {
        return false;
    }

    target.damage += damage;

    if (std::cmp_greater_equal(target.damage, target.unitType->limit))
    {
        return false;
    }

    if (damage != 0)
    {
        game.events(battle_event::HullDamaged{.unitIndex = game.battlefield.unitIndex(target)});
    }

    const Dice dice{game.rng};

    if (((target.unitType->flags & unit_type_flag::criticalTable) != 0U) &&
        ((dice.roll("critical_hit:1") % 3 == 0) || (damage == 0)) && !resolveCritical(game, dice, target))
    {
        return false;
    }

    int16_t * loss = &game.battlefield.armies.at(target.side).losses.at(target.detachment);
    *loss = chargeLoss(*loss, target, 2);
    return true;
}
