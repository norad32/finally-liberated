#include "battle/combat/targeting.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/separation.hpp"
#include "battle/combat/tower_power.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstdint>

namespace
{

constexpr int rankBonus = 15;
constexpr int rangeScale = 5;
constexpr int baseChance = 25;

} // namespace

int combat::relativeFacing(const Unit * attacker, const Unit & target)
{
    if (attacker == nullptr)
    {
        return 0;
    }

    const int facing = board::facing(unitFrame(target));
    const int direction =
        tileDirection(target.position.x, target.position.y, attacker->position.x, attacker->position.y, facing);
    return binary::masked((direction - facing), board::directionMask);
}

int combat::protection(const UnitType & unitType, int row, int facing)
{
    const int frontOrSide = (facing < 2) || (facing == board::directions - 1) ? 2 : 3;
    const int column = facing == 4 ? 4 : frontOrSide;
    return static_cast<int8_t>(unitType.armour.at(row).at(column));
}

int combat::averageArmour(const Unit & attacker, const Unit & target)
{
    const int facing = combat::relativeFacing(&attacker, target);
    int total = 0;
    int n = 0;

    for (; n < 4; n++)
    {
        const int rating = combat::protection(*target.unitType, n, facing);

        if (rating == 0)
        {
            break;
        }

        total += rating;
    }

    return (n != 0) ? total / n : 0;
}

int hitChance(const Battlefield & battlefield, const Unit & attacker, const Unit & target, int weaponSlotIndex)
{
    const Weapon * weapon = unitWeapon(attacker, weaponSlotIndex);
    const Tile * tile = mapTile(battlefield.map, target.position.x, target.position.y);

    if ((weapon == nullptr) || (tile == nullptr))
    {
        return 0;
    }

    if ((attacker.armyIndex == 0) && battlefield.battle && battlefield.battle->cheats.cleansingFire)
    {
        return board::percent;
    }

    const int penalty =
        ((weapon->flags & weapon_flag::ignoresCover) != 0U) ? 0 : coverValue(*tile) + (target.entrenched ? 20 : 0);
    /* Truncate cover, formation skill and range separately to preserve hit chances. */
    int chance = (board::percent - penalty) * attacker.unitType->baseHitChance.at(weaponSlotIndex) / board::percent;
    chance = (board::percent + (rankBonus * (detachmentExperience(battlefield, attacker.armyIndex, attacker.detachment) - 1))) *
             chance / board::percent;

    if (weapon->range != 0U)
    {
        chance = ((rangeScale * weapon->range) - (2 * combat::separation(attacker, target))) * chance / (4 * weapon->range);
    }

    return chance;
}

namespace
{

/* Lifting a squad removes all its members, so do not divide by the survivor count or apply
   the ordinary penetration test. */
int liftValue(const UnitType & unitType)
{
    constexpr int thirdShare = 33;
    constexpr int halfShare = 50;
    const UnitClass unitClass = unitType.unitClass();

    if (unitClass == UnitClass::Titan)
    {
        return 0;
    }

    return unitType.cost * ((unitClass == UnitClass::Walker) || (unitClass == UnitClass::SuperHeavy) ? thirdShare : halfShare);
}

int penetrationShare(int penetration, int armour)
{
    // The estimate assumes a wider range than the armour rolls really have.
    constexpr int spread = 4;
    const int upper = armour * (10 + spread) / 10;
    const int lower = armour * (10 - spread) / 10;

    if (upper <= penetration)
    {
        return board::percent;
    }

    return lower > penetration ? 0 : (penetration - lower) * board::percent / (upper + 1 - lower);
}

} // namespace

int targetValue(const Battlefield & battlefield, Dice dice, const Unit & attacker, const Unit & target, int weaponSlotIndex)
{
    const Weapon * weapon = unitWeapon(attacker, weaponSlotIndex);

    if (weapon == nullptr)
    {
        return 0;
    }

    if (weapon->effect() == WeaponEffect::LiftaDroppa)
    {
        return liftValue(*target.unitType);
    }

    Weapon preview{};
    int chance{};

    if (weapon->effect() == WeaponEffect::WeirdboyTower)
    {
        preview = *weapon;

        if (const auto power = combat::towerPower(battlefield, dice, attacker))
        {
            preview.penetration = static_cast<int8_t>(power->strength);
            preview.rateOfFire = static_cast<int8_t>(power->shots);
            chance = power->chance;
        }

        weapon = &preview;
    }
    else if (weapon->effect() == WeaponEffect::BubbleChukka)
    {
        if (target.unitType->unitClass() == UnitClass::Infantry)
        {
            return 0;
        }

        chance = baseChance;
    }
    else
    {
        chance = hitChance(battlefield, attacker, target, weaponSlotIndex);
    }

    int value = target.unitType->cost * (chance > board::percent ? board::percent : chance);
    value = value * penetrationShare(weapon->penetration, combat::averageArmour(attacker, target)) / board::percent;

    if ((target.flags & unit_flag::multipleHits) != 0U)
    {
        const int left = target.shields - target.shieldsDown + target.unitType->hits - target.hitsTaken;

        if (left > 1)
        {
            value /= left;
        }
    }

    if (target.isSquad())
    {
        const int live = combat::survivors(target);
        value = (live != 0) ? value / live * weapon->rateOfFire : 0;
    }

    return value;
}

namespace
{

bool inRange(const Battlefield & battlefield, const Unit & attacker, const Unit & target, WeaponBank profile)
{
    if ((profile.end < 0) || !target.isActive() || !hostile(battlefield, attacker.armyIndex, target.armyIndex))
    {
        return false;
    }

    int d = combat::separation(attacker, target);

    if ((target.unitType->flags & unit_type_flag::strikeCraft) != 0U)
    {
        if (profile.antiAir)
        {
            d /= 2;
        }
        else if (d > combat::strikeRange)
        {
            return false;
        }
    }

    if ((d == 0) || (d < profile.minimum) || (d > profile.maximum))
    {
        return false;
    }

    return (profile.indirect && ((target.flags & binary::bit(attacker.armyIndex)) != 0U)) ||
           hasLineOfSight(battlefield.map, attacker, target);
}

} // namespace

/* Initial selection retains the last eligible foe. Cycling instead
   stops at the first eligible successor, wrapping to the current foe. */
void chooseTarget(Battlefield & battlefield, Unit & unit, bool cycle)
{
    const WeaponBank profile = weaponBank(unit, battlefield.battle->bank);
    battlefield.battle->bank = profile.bank;

    if ((unit.target >= 0) && inRange(battlefield, unit, battlefield.units.at(unit.target), profile))
    {
        if (!cycle)
        {
            return;
        }

        for (int j = 1; j < battlefield.count; j++)
        {
            const int i = (unit.target + j) % battlefield.count;

            if (inRange(battlefield, unit, battlefield.units.at(i), profile))
            {
                unit.target = i;
                return;
            }
        }

        return;
    }

    unit.target = -1;

    for (int i = 0; i < battlefield.count; i++)
    {
        if (inRange(battlefield, unit, battlefield.units.at(i), profile))
        {
            unit.target = i;
        }
    }
}
