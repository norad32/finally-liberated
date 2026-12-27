#include "battle/combat/targeting.hpp"
#include "battle/combat/combat_rules.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>

namespace
{

constexpr int rankBonus = 15;
constexpr int rangeScale = 5;
constexpr int chargeRange = 7;
constexpr int chargeChoices = 5;
constexpr int chargeThreshold = 39;
constexpr int baseChance = 25;

} // namespace

int combat::separation(const Unit & attacker, const Unit & target)
{
    return staggeredDistance(attacker.position, target.position);
}

int combat::relativeHeading(const Unit * attacker, const Unit & target)
{
    if (attacker == nullptr)
    {
        return 0;
    }

    const int heading = board::heading(unitFrame(target));
    const int direction =
        tileDirection(target.position.x, target.position.y, attacker->position.x, attacker->position.y, heading);
    return binary::masked((direction - heading), board::directionMask);
}

int combat::protection(const UnitType & unitType, int row, int heading)
{
    const int frontOrSide = (heading < 2) || (heading == board::directions - 1) ? 2 : 3;
    const int column = heading == 4 ? 4 : frontOrSide;
    return static_cast<int8_t>(unitType.armour.at(row).at(column));
}

int combat::averageArmour(const Unit & attacker, const Unit & target)
{
    const int heading = combat::relativeHeading(&attacker, target);
    int total = 0;
    int n = 0;

    for (; n < 4; n++)
    {
        const int rating = combat::protection(*target.unitType, n, heading);

        if (rating == 0)
        {
            break;
        }

        total += rating;
    }

    return (n != 0) ? total / n : 0;
}

int detachmentExperience(const Battlefield & battlefield, int side, int detachment)
{
    return (side == battlefield.viewer) && (battlefield.forceCount != 0)
               ? battlefield.armies.at(side).roster.experience.at(detachment)
               : 1;
}

int hitChance(const Battlefield & battlefield, const Unit & attacker, const Unit & target, int slot)
{
    const Weapon * weapon = unitWeapon(attacker, slot);
    const Cell * cell = mapCell(battlefield.map, target.position.x, target.position.y);

    if ((weapon == nullptr) || (cell == nullptr))
    {
        return 0;
    }

    const int penalty = ((weapon->flags & weapon_flag::ignoresCover) != 0U) ? 0 : coverValue(*cell) + (target.dugIn ? 20 : 0);
    /* Truncate cover, formation skill and range separately to preserve hit chances. */
    int chance = (board::percent - penalty) * attacker.unitType->second.at(slot) / board::percent;
    chance = (board::percent + (rankBonus * (detachmentExperience(battlefield, attacker.side, attacker.detachment) - 1))) *
             chance / board::percent;

    if (weapon->range != 0U)
    {
        chance = ((rangeScale * weapon->range) - (2 * combat::separation(attacker, target))) * chance / (4 * weapon->range);
    }

    return chance;
}

namespace
{

/* The tower draws power from nearby allies on each evaluation. Zero charge deliberately
   enters the second bracket. Preview suppresses the sparks, but equipped allies and
   overload still consume draws. */
int towerPreview(const Battlefield & battlefield, Dice dice, const Unit & unit, Weapon & preview)
{
    int charge = 0;

    for (const Unit & ally : battlefield.allUnits())
    {
        if (hostile(battlefield, ally.side, unit.side) || !ally.isActive())
        {
            continue;
        }

        const int distance = combat::separation(ally, unit);

        if ((distance == 0) || (distance >= chargeRange))
        {
            continue;
        }

        if (ally.isSquad())
        {
            charge += 2;
        }
        else if ((ally.flags & unit_flag::shielded) != 0U)
        {
            charge++;
        }
        else if (ally.isTitan())
        {
            charge += 1 + (dice.roll("special_parameters:1") % chargeChoices);
        }
    }

    if ((charge > chargeThreshold) && (dice.roll("special_parameters:3") % chargeChoices == 0))
    {
        return 0;
    }

    constexpr int tierWidth = 10;
    constexpr int peakTier = 5;
    constexpr int penetrationStep = 20;
    constexpr int maxCharge = peakTier * tierWidth;
    constexpr int highMultiplier = 6;
    constexpr int peakMultiplier = 8;
    const int scale = charge == 0 ? 2 : std::min(peakTier, 1 + ((charge - 1) / tierWidth));
    preview.penetration = static_cast<int8_t>(penetrationStep * (scale + 1));
    int multiplier = scale;

    if (scale == peakTier)
    {
        multiplier = charge <= maxCharge ? highMultiplier : peakMultiplier;
    }

    preview.multiplier = static_cast<int8_t>(multiplier);
    return unit.unitType->second.front() / peakTier * scale;
}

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

    return unitType.price * ((unitClass == UnitClass::Walker) || (unitClass == UnitClass::SuperHeavy) ? thirdShare : halfShare);
}

// The percentage of armour rolls that a weapon beats.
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

int targetValue(const Battlefield & battlefield, Dice dice, const Unit & attacker, const Unit & target, int slot)
{
    const Weapon * weapon = unitWeapon(attacker, slot);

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
        chance = towerPreview(battlefield, dice, attacker, preview);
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
        chance = hitChance(battlefield, attacker, target, slot);
    }

    int value = target.unitType->price * (chance > board::percent ? board::percent : chance);
    value = value * penetrationShare(weapon->penetration, combat::averageArmour(attacker, target)) / board::percent;

    if ((target.flags & unit_flag::shielded) != 0U)
    {
        const int left = target.capacity - target.shieldsDown + target.unitType->limit - target.damage;

        if (left > 1)
        {
            value /= left;
        }
    }

    if (target.isSquad())
    {
        const int live = combat::survivors(target);
        value = (live != 0) ? value / live * weapon->multiplier : 0;
    }

    return value;
}

namespace
{

bool inRange(const Battlefield & battlefield, const Unit & attacker, const Unit & target, WeaponProfile profile)
{
    if ((profile.end < 0) || !target.isActive() || !hostile(battlefield, attacker.side, target.side))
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

    return (profile.indirect && ((target.flags & binary::bit(attacker.side)) != 0U)) ||
           hasLineOfSight(battlefield.map, attacker, target);
}

} // namespace

/* Initial selection retains the last eligible foe. Cycling instead
   stops at the first eligible successor, wrapping to the current foe. */
void chooseTarget(Battlefield & battlefield, Unit & unit, bool cycle)
{
    const WeaponProfile profile = weaponProfile(unit, battlefield.battle->bank);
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
