#include "battle/targeting.hpp"
#include "battle/combat_rules.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>

namespace combat_rules
{

constexpr int rankBonus = 15;
constexpr int rangeScale = 5;
constexpr int chargeRange = 7;
constexpr int chargeChoices = 5;
constexpr int chargeThreshold = 39;
constexpr int specialEffect = 0x4000000c;
constexpr unsigned effectFlag = 0x40000000U;
constexpr int fallbackGun = 1011;
constexpr int baseChance = 25;

} // namespace combat_rules

int combat::separation(const Unit * attacker, const Unit * target)
{
    return staggeredDistance(attacker->position.x, attacker->position.y, target->position.x, target->position.y);
}

int combat::relativeHeading(const Unit * attacker, const Unit * target)
{
    if (attacker == nullptr)
    {
        return 0;
    }

    const int heading = board::heading(unitFrame(target));
    const int direction =
        tileDirection(target->position.x, target->position.y, attacker->position.x, attacker->position.y, heading);
    return binary::masked((direction - heading), board::directionMask);
}

int combat::protection(const UnitType * unitType, int row, int heading)
{
    const int frontOrSide = (heading < 2) || (heading == board::directions - 1) ? 2 : 3;
    const int column = heading == 4 ? 4 : frontOrSide;
    return static_cast<int8_t>(unitType->armour.at(row).at(column));
}

int combat::averageArmour(const Unit * attacker, const Unit * target)
{
    const int heading = combat::relativeHeading(attacker, target);
    int total = 0;
    int n = 0;

    for (; n < 4; n++)
    {
        const int rating = combat::protection(target->unitType, n, heading);

        if (rating == 0)
        {
            break;
        }

        total += rating;
    }

    return (n != 0) ? total / n : 0;
}

int detachmentExperience(const Session * session, int side, int detachment)
{
    return (side == session->owner) && (session->force_count != 0) ? session->armies.at(side).roster.experience.at(detachment)
                                                                   : 1;
}

int hitChance(const Session * session, const Unit * attacker, const Unit * target, int slot)
{
    const Weapon * weapon = unitWeapon(attacker, slot);
    const Cell * cell = mapCell(&session->map, target->position.x, target->position.y);

    if ((weapon == nullptr) || (cell == nullptr))
    {
        return 0;
    }

    const int penalty = ((weapon->flags & 0x8000000U) != 0U) ? 0 : coverValue(cell) + (target->covered ? 20 : 0);
    /* Truncate cover, formation skill and range separately to preserve hit chances. */
    int chance = (board::percent - penalty) * attacker->unitType->second.at(slot) / board::percent;
    chance = (board::percent +
              (combat_rules::rankBonus * (detachmentExperience(session, attacker->side, attacker->detachment) - 1))) *
             chance / board::percent;

    if (weapon->range != 0U)
    {
        chance = ((combat_rules::rangeScale * weapon->range) - (2 * combat::separation(attacker, target))) * chance /
                 (4 * weapon->range);
    }

    return chance;
}

namespace
{

/* The tower draws power from nearby allies on each evaluation. Zero charge deliberately
   enters the second bracket. Preview suppresses the sparks, but equipped allies and
   overload still consume draws. */
int towerPreview(Game & game, const Unit * unit, Weapon * preview)
{
    const Session * session = &game.session;
    int charge = 0;

    for (int i = 0; i < session->count; i++)
    {
        const Unit * ally = &session->units.at(i);

        if (hostile(*session, ally->side, unit->side) || ((ally->flags & unit_flag::inactive) != 0U))
        {
            continue;
        }

        const int distance = combat::separation(ally, unit);

        if ((distance == 0) || (distance >= combat_rules::chargeRange))
        {
            continue;
        }

        if ((ally->flags & unit_flag::squad) != 0U)
        {
            charge += 2;
        }
        else if ((ally->flags & unit_flag::shielded) != 0U)
        {
            charge++;
        }
        else if ((ally->flags & unit_flag::titan) != 0U)
        {
            charge += 1 + (battleDrawAt(&game.rng, "special_parameters:1") % combat_rules::chargeChoices);
        }
    }

    if ((charge > combat_rules::chargeThreshold) &&
        (battleDrawAt(&game.rng, "special_parameters:3") % combat_rules::chargeChoices == 0))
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
    preview->penetration = static_cast<int8_t>(penetrationStep * (scale + 1));
    int multiplier = scale;

    if (scale == peakTier)
    {
        multiplier = charge <= maxCharge ? highMultiplier : peakMultiplier;
    }

    preview->multiplier = static_cast<int8_t>(multiplier);
    return unit->unitType->second.front() / peakTier * scale;
}

/* Lifting a squad removes all its members, so do not divide by the survivor count or apply
   the ordinary penetration test. */
int liftValue(const UnitType & unitType)
{
    constexpr int thirdShare = 33;
    constexpr int halfShare = 50;
    constexpr int heavyVehicle = 6;
    const int kind = unit_type_flag::kind(unitType.flags);

    if (kind == combat_rules::titan)
    {
        return 0;
    }

    return unitType.price * ((kind == 4) || (kind == heavyVehicle) ? thirdShare : halfShare);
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

int targetValue(Game * game, const Unit * attacker, const Unit * target, int slot)
{
    const Session * session = &game->session;
    const Weapon * weapon = unitWeapon(attacker, slot);

    if (weapon == nullptr)
    {
        return 0;
    }

    if ((weapon->flags & combat_rules::effectMask) == combat_rules::burstEffect)
    {
        return liftValue(*target->unitType);
    }

    Weapon preview{};
    int chance{};

    if ((weapon->flags & combat_rules::effectMask) == combat_rules::specialEffect)
    {
        preview = *weapon;
        chance = towerPreview(*game, attacker, &preview);
        weapon = &preview;
    }
    else if (((weapon->flags & combat_rules::effectFlag) == 0U) && (weapon->key == combat_rules::fallbackGun))
    {
        if ((target->unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry)
        {
            return 0;
        }

        chance = combat_rules::baseChance;
    }
    else
    {
        chance = hitChance(session, attacker, target, slot);
    }

    int value = target->unitType->price * (chance > board::percent ? board::percent : chance);
    value = value * penetrationShare(weapon->penetration, combat::averageArmour(attacker, target)) / board::percent;

    if ((target->flags & unit_flag::shielded) != 0U)
    {
        const int left = target->capacity - target->shields_down + target->unitType->limit - target->damage;

        if (left > 1)
        {
            value /= left;
        }
    }

    if ((target->flags & unit_flag::squad) != 0U)
    {
        const int live = combat_rules::survivors(target);
        value = (live != 0) ? value / live * weapon->multiplier : 0;
    }

    return value;
}

namespace
{

bool inRange(const Session * session, const Unit * attacker, const Unit * target, WeaponProfile profile)
{
    if ((profile.end < 0) || ((target->flags & unit_flag::inactive) != 0U) || !hostile(*session, attacker->side, target->side))
    {
        return false;
    }

    int d = combat::separation(attacker, target);

    if ((target->unitType->flags & combat_rules::singleShot) != 0U)
    {
        if (profile.anti_air)
        {
            d /= 2;
        }
        else if (d > combat_rules::shortRange)
        {
            return false;
        }
    }

    if ((d == 0) || (d < profile.minimum) || (d > profile.maximum))
    {
        return false;
    }

    return (profile.indirect && ((target->flags & binary::bit(attacker->side)) != 0U)) || lineOfSight(&session->map,
                                                                                                      attacker->position.x,
                                                                                                      attacker->position.y,
                                                                                                      sightHeight(*attacker),
                                                                                                      target->position.x,
                                                                                                      target->position.y,
                                                                                                      sightHeight(*target));
}

} // namespace

/* Initial selection retains the last eligible foe. Cycling instead
   stops at the first eligible successor, wrapping to the current foe. */
void chooseTarget(Session * session, Unit * unit, bool cycle)
{
    const WeaponProfile profile = weaponProfile(unit, &session->battle->bank);

    if ((unit->target >= 0) && inRange(session, unit, &session->units.at(unit->target), profile))
    {
        if (!cycle)
        {
            return;
        }

        for (int j = 1; j < session->count; j++)
        {
            const int i = (unit->target + j) % session->count;

            if (inRange(session, unit, &session->units.at(i), profile))
            {
                unit->target = i;
                return;
            }
        }

        return;
    }

    unit->target = -1;

    for (int i = 0; i < session->count; i++)
    {
        if (inRange(session, unit, &session->units.at(i), profile))
        {
            unit->target = i;
        }
    }
}
