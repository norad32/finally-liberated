#include "battle/ai/assessment.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/movement/route_search.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <cstdint>
#include <optional>
#include <utility>

namespace
{

constexpr int distancePenalty = 10;
constexpr int defaultScore = 10;
constexpr int maximumRating = 100;
constexpr int noScore = -1000000;

struct Choices
{
    int move{noScore};
    int approach{-1};
    int shot{};
    int target{-1};
    int close{};
    int contact{};
    int scanned{-1};
    int range{UINT8_MAX};
    int score{};
    int total{};
    std::optional<uint32_t> laterTarget;
};

bool enemy(const Battlefield & battlefield, const Unit & unit, const Unit & other)
{
    return other.isActive() && hostile(battlefield, other.armyIndex, unit.armyIndex);
}

bool canFight(const Unit & unit)
{
    return (unit.timing != nullptr) && (unit.timing->closeCombat.at(unit.entrenched ? 1 : 0).front().count != 0);
}

void closeRating(Battlefield & battlefield, Unit & attacker, int i, Choices * c)
{
    const Unit & target = battlefield.units.at(i);

    if ((staggeredDistance(attacker.position, target.position) > attacker.unitType->halfMovementRate) || !canFight(attacker) ||
        !canFight(target))
    {
        return;
    }

    const int value = closeCombatValue(attacker, target);

    if (value <= c->close)
    {
        return;
    }

    const int cost = routeCost(battlefield, attacker, target.position.x, target.position.y, true);

    if ((cost != 0) && (cost <= attacker.movementPoints + 1))
    {
        c->close = value;
        c->contact = i;
    }
}

void rateFirstTarget(Choices * c, Unit & attacker, Battlefield & battlefield, bool first, int i, int d, int targetScore)
{
    if (first)
    {
        if ((attacker.flags & unit_flag::strikeCraft) == 0U)
        {
            closeRating(battlefield, attacker, i, c);
        }

        if (((targetScore != 0) || ((attacker.flags & unit_flag::strikeCraft) == 0U)) &&
            (targetScore - (distancePenalty * d) > c->move))
        {
            c->move = targetScore - (distancePenalty * d);
            c->approach = i;
        }
    }
}

void recordLaterTarget(const Battlefield & battlefield, bool first, int target, Choices & c)
{
    if (!first)
    {
        c.laterTarget = target < 0 ? 0 : std::to_underlying(battlefield.units.at(target).id) + 1;
    }
}

/* The first gun also chooses the approach and whether to enter Close Combat. Later guns
   reuse its rating while the chosen distance fits. */
void selectTarget(Battlefield & battlefield,
                  Dice dice,
                  Unit & attacker,
                  const Weapon & weapon,
                  int weaponSlotIndex,
                  Choices * c)
{
    const bool first = c->move == noScore;
    const bool indirect = !weapon.needsLineOfSight();
    int best = -1;
    int value = static_cast<int>(!first);
    int range = weapon.range;
    int fallback = -1;
    int spotted = 0;

    for (int i = 0; i < battlefield.count; i++)
    {
        const Unit & target = battlefield.units.at(i);

        if (!enemy(battlefield, attacker, target))
        {
            continue;
        }

        const int d = staggeredDistance(attacker.position, target.position);

        if (!first && !weaponReaches(weapon, d))
        {
            continue;
        }

        const int targetScore = targetValue(battlefield, dice, attacker, target, weaponSlotIndex);
        /* The initial search rates every enemy. Subsequent searches update the scratch target only
           for enemies in range. */
        c->scanned = i;

        rateFirstTarget(c, attacker, battlefield, first, i, d, targetScore);

        if ((targetScore == 0) || !weaponReaches(weapon, d))
        {
            continue;
        }

        if (((targetScore > value) || ((targetScore == value) && (d < range))) &&
            hasLineOfSight(battlefield.map, attacker, target))
        {
            best = i;
            range = d;
            value = targetScore;
        }
        else if (indirect && ((target.flags & binary::bit(attacker.armyIndex)) != 0U) && (targetScore > spotted))
        {
            fallback = i;
            spotted = targetScore;
        }
    }

    if ((best < 0) && (fallback >= 0))
    {
        best = fallback;
        value = spotted;

        if (!first)
        {
            range = staggeredDistance(attacker.position, battlefield.units.at(best).position);
        }
    }

    if ((c->target < 0) && (best >= 0))
    {
        c->target = best;
        c->shot = value;
    }

    recordLaterTarget(battlefield, first, best, *c);
    c->score = value;
    c->range = best < 0 ? UINT8_MAX : range;
}

void rateWeapon(Battlefield & battlefield, Dice dice, Unit & unit, Choices & c, int bank)
{
    if (weapon_bank::value(unit.shotsRemaining, bank) != 0)
    {
        c.scanned = -1;
        const WeaponBank profile = weaponBank(unit, bank);

        for (int j = profile.first; j < profile.end; j++)
        {
            if (weaponDisabled(unit, j))
            {
                continue;
            }

            const Weapon * weapon = unitWeapon(unit, j);

            if (weapon == nullptr)
            {
                break;
            }

            if ((c.move == noScore) || !weaponReaches(*weapon, c.range))
            {
                selectTarget(battlefield, dice, unit, *weapon, j, &c);

                if (c.scanned < 0)
                {
                    break;
                }
            }

            c.total += c.score;
        }
    }
}

Assessment chooseAction(Battlefield & battlefield, Unit & unit, Choices & c, int fireAction)
{
    Assessment result = {.target = c.scanned, .weaponsRated = true, .laterTarget = c.laterTarget};

    if (c.move == noScore)
    {
        if (unit.movementPoints == 0)
        {
            result.holds = true;
            return result;
        }

        for (int i = 0; i < battlefield.count; i++)
        {
            if (enemy(battlefield, unit, battlefield.units.at(i)))
            {
                closeRating(battlefield, unit, i, &c);
            }
        }

        result.rating.action = c.close > 0 ? ai_order::closeCombat : ai_order::reposition;
        result.total = result.rating.score = c.close > 0 ? c.close : defaultScore;
        result.target = c.close > 0 ? c.contact : -1;
        return result;
    }

    if ((c.total != 0) && (c.shot != 0))
    {
        c.move = static_cast<int32_t>(static_cast<uint32_t>(c.move) * static_cast<uint32_t>(c.total)) / c.shot;
        c.shot = c.total;
    }

    result.rating = {.action = fireAction, .score = c.shot};
    result.target = c.target;
    c.move /= 3;

    if (c.move < 0)
    {
        c.move = defaultScore;
    }

    if (c.move > c.total)
    {
        c.total = c.move;
        result.rating = {.action = ai_order::reposition, .score = c.move};
        result.target = c.approach;
    }

    if (c.close > c.total)
    {
        result.rating = {.action = ai_order::closeCombat, .score = c.close};
        result.target = c.contact;
    }

    result.total = result.rating.score;
    return result;
}

} // namespace

Assessment assessUnit(Battlefield & battlefield, Dice dice, Unit & unit)
{
    if (((unit.flags & (unit_flag::done | unit_flag::embarked)) != 0U) ||
        ((unit.movementPoints == 0) && (unit.shotsRemaining == 0)))
    {
        return {};
    }

    /* The detachment's total includes parked flyers, but no individual rating is installed
       until the plane enters play. */
    if (unit.isDestroyed() && (unit.position.y == -2))
    {
        return {.total = maximumRating};
    }

    Choices c;
    int action = ai_order::fire;

    for (int bank = weapon_bank::primary; bank < weapon_bank::banks; bank++)
    {
        rateWeapon(battlefield, dice, unit, c, bank);

        if (c.target < 0)
        {
            action++;
        }
    }

    return chooseAction(battlefield, unit, c, action);
}
