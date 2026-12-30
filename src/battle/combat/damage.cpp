#include "battle/combat/damage.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/deflector_shield.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/map/sight.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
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

constexpr int lastRearFacing = 5;
constexpr int armourBase = 75;
constexpr int armourSpread = 51;
constexpr int specialGun = 1026;
constexpr int weaponSlotCount = 6;
constexpr unsigned shieldMask = 0x8400U;
constexpr int systems = 8;

void varyOffset(Dice dice, int facing, int & x, int & y)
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

    const int n = dice.roll(sites.at(size_t{2} * facing));
    const int sign = (binary::parity(dice.roll(sites.at((2 * facing) + 1))) != 0) ? -1 : 1;

    if (binary::parity(facing) != 0)
    {
        x -= n % x;

        if (facing < 4)
        {
            x = -x;
        }
    }
    else if (binary::masked(facing, 2U) != 0)
    {
        y = (y - (n % y)) * sign;

        if (facing == 2)
        {
            x = -x;
        }
    }
    else
    {
        x = (n % x) * sign;
    }

    if ((facing >= 3) && (facing <= lastRearFacing))
    {
        y = -y;
    }
}

int rollArmour(Dice dice, const Unit * attacker, const Unit & target, combat::Impact & impact)
{
    const int facing = combat::relativeFacing(attacker, target);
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
    const int targetFacing = board::facing(unitFrame(target));
    Pixel offset = combat::project(targetFacing, {.x = u, .y = v});

    if (binary::masked(targetFacing, 3U) == 2)
    {
        varyOffset(dice, facing, offset.y, offset.x);
    }
    else
    {
        varyOffset(dice, facing, offset.x, offset.y);
    }

    impact.point.x += offset.x;
    impact.point.y += offset.y - z;
    impact.heightOffset = z;
    return (armourBase + (dice.roll("roll_armor:2") % armourSpread)) * combat::protection(*target.unitType, row, facing) /
           board::percent;
}

} // namespace

/* The impact test and the later projectile callback each test the shield. The original
   negates the draw before taking the remainder, so only zero fails, and an intact Kustom
   Force Field is never spent. */
bool combat::shieldHit(BattleGame & game, Unit & unit, const Weapon & weapon, bool apply)
{
    if (unit.shieldsDown >= unit.shields)
    {
        return false;
    }

    if (unit.unitType->shieldType == shield_type::kustomForceField)
    {
        if (Dice{game.random}.roll(apply ? "shield_hit:1" : "shield_hit:2") == 0)
        {
            return false;
        }
    }
    else if (apply)
    {
        if (weapon.key == specialGun)
        {
            unit.shieldsDown = unit.shields;
        }
        else
        {
            unit.shieldsDown++;
        }
    }

    if (apply)
    {
        int16_t * loss = &game.battlefield.armies.at(unit.armyIndex).losses.at(unit.detachment);
        *loss = chargeLoss(*loss, unit, 1);
        game.events(battle_event::ShieldHeld{.unitIndex = game.battlefield.unitIndex(unit)});
    }

    return true;
}

combat::Impact combat::impact(BattleGame & game, const Unit * attacker, Unit & target, const Weapon & weapon, Pixel aim)
{
    if ((target.armyIndex == 0) && game.battlefield.battle->cheats.whiteDwarf)
    {
        return {.result = ImpactResult::Stopped, .point = aim};
    }

    if ((attacker != nullptr) && game.battlefield.battle->deflectorShields && !target.isTitan())
    {
        const Map & map = game.battlefield.map;
        Position start = attacker->position;
        const Position end = target.position;
        const int direction = tileDirection(start.x, start.y, end.x, end.y, 0);

        for (int i = 0; (i < weaponSlotCount) && combat::coveredByDeflectorShield(map, start); i++)
        {
            start = board::adjacent(start, direction);
        }

        const bool indirect = weapon.isIndirect();
        std::optional<TilePosition> shieldTile;

        if (!indirect)
        {
            shieldTile = traceShotObstruction(map, start, end, true);
        }
        else if (combat::coveredByDeflectorShield(map, end))
        {
            shieldTile = TilePosition{.column = end.x, .row = end.y};
        }

        if (shieldTile && ((Dice{game.random}.roll(indirect ? "resolve_impact:1" : "resolve_impact:2") % 3) != 0))
        {
            return {.result = ImpactResult::Deflected, .point = aim, .deflection = shieldTile};
        }
    }

    Impact hit{.point = aim};
    const int armour = rollArmour(Dice{game.random}, attacker, target, hit);

    if (((target.flags & shieldMask) == unit_flag::multipleHits) && combat::shieldHit(game, target, weapon, false))
    {
        hit.result = ImpactResult::Intercepted;
    }
    else
    {
        hit.result = armour > weapon.penetration ? ImpactResult::Stopped : ImpactResult::Penetrated;
    }

    return hit;
}

namespace
{

void damageSystem(const BattleGame & game, Unit & target, unsigned systemIndex)
{
    target.damagedSystems |= binary::bit(systemIndex);
    game.events(battle_event::PartDestroyed{
        .unitIndex = game.battlefield.unitIndex(target),
        .systemIndex = static_cast<int>(systemIndex),
    });
}

void disableWeapon(const BattleGame & game, Unit & target, int weaponSlot, bool permanent, unsigned systemIndex)
{
    if ((weaponSlot < 0) || std::cmp_greater_equal(weaponSlot, target.unitType->count))
    {
        return;
    }

    const Weapon * gun = unitWeapon(target, weaponSlot);
    unsigned mask = binary::bit(weaponSlot);

    if ((gun != nullptr) && (gun->key == specialGun))
    {
        mask |= mask << 1U;
    }

    target.disabledWeaponSlotsAndDrive |= mask;

    if (!permanent)
    {
        return;
    }

    target.markedWeaponSlotsAndDrive |= mask;

    if (systemIndex >= systems)
    {
        return;
    }

    damageSystem(game, target, systemIndex);
    game.events(battle_event::SystemDamaged{.unitIndex = game.battlefield.unitIndex(target)});
}

bool resolveCritical(const BattleGame & game, Dice dice, Unit & target)
{
    int index = 1 + (dice.roll("critical_hit:2") % board::dieSides);
    index += dice.roll("critical_hit:3") % board::dieSides;
    const uint32_t entry = target.unitType->damage.at(index);
    const bool permanent = (entry & 0xff00U) != 0;
    const int weaponSlot = binary::signExtend(static_cast<uint8_t>(entry >> 16U));
    const unsigned systemIndex = entry >> 24U;

    switch (entry & UINT8_MAX)
    {
        case 1:
            if (permanent)
            {
                target.markedWeaponSlotsAndDrive |= drive_flag::destroyed;

                if ((weaponSlot != 0) && (systemIndex < systems))
                {
                    damageSystem(game, target, systemIndex);
                }
            }

            target.disabledWeaponSlotsAndDrive |= drive_flag::destroyed;
            break;

        case 2:
            disableWeapon(game, target, weaponSlot, permanent, systemIndex);
            break;

        case 3:
            if (permanent)
            {
                target.hitsTaken = target.unitType->hits;
                return false;
            }

            target.disabledWeaponSlotsAndDrive |= drive_flag::damaged;
            break;

        case 4:
            break;

        default:
            if (std::cmp_greater_equal(++target.hitsTaken, target.unitType->hits))
            {
                return false;
            }
    }

    return true;
}

} // namespace

bool combat::absorbDamage(BattleGame & game, Unit & target, int damage)
{
    if ((target.flags & unit_flag::multipleHits) == 0U)
    {
        return false;
    }

    target.hitsTaken += damage;

    if (std::cmp_greater_equal(target.hitsTaken, target.unitType->hits))
    {
        return false;
    }

    if (damage != 0)
    {
        game.events(battle_event::HullDamaged{.unitIndex = game.battlefield.unitIndex(target)});
    }

    const Dice dice{game.random};

    if (((target.unitType->flags & unit_type_flag::criticalTable) != 0U) &&
        ((dice.roll("critical_hit:1") % 3 == 0) || (damage == 0)) && !resolveCritical(game, dice, target))
    {
        return false;
    }

    int16_t * loss = &game.battlefield.armies.at(target.armyIndex).losses.at(target.detachment);
    *loss = chargeLoss(*loss, target, 2);
    return true;
}
