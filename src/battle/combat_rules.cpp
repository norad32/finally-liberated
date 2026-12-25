#include "fl/battle/combat_rules.hpp"
#include "battle/combat_rules.hpp"
#include "fl/battle.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <array>
#include <cstdint>
#include <utility>

namespace combat_rules
{

constexpr int maximumPenalty = 50;
constexpr unsigned weaponTrait = 0x100U;
constexpr unsigned traitShift = 9U;
constexpr unsigned traitMask = 7U;
constexpr unsigned armoured = 0x8000U;
constexpr unsigned closeCombatTrait = 0x10000U;
constexpr int invalidScore = 1000;
constexpr int weightLimit = 10;

} // namespace combat_rules

/* Losses include the low update bit, even in the percentage calculation. */
int16_t chargeLoss(int16_t losses, const Unit * unit, int mode)
{
    int price = unit->unitType->price;
    const int hits = binary::signExtend(unit->unitType->limit);

    if ((mode == 2) || ((mode == 3) && ((unit->flags & unit_flag::shielded) != 0U)))
    {
        price = (hits != 0) ? price / (2 * hits) : 0;
    }

    if (mode == 3)
    {
        price /= 3;
    }

    if ((mode != 0) && (mode != 2) && (mode != 3))
    {
        price = 0;
    }

    // The saved loss counter wraps at 16 bits, including its update flag.
    const unsigned total = (static_cast<unsigned>(losses) & ~1U) + static_cast<unsigned>(price);
    return static_cast<int16_t>(total | 1U);
}

int lossPercent(int losses, int baseline)
{
    return (baseline != 0) ? losses * board::percent / baseline : 0;
}

int lossPenalty(int percent)
{
    if (percent <= combat_rules::lossThreshold)
    {
        return 0;
    }

    return percent >= board::percent ? combat_rules::maximumPenalty : (percent - combat_rules::lossThreshold) * 2 / 3;
}

CloseCombatScore closeCombatRating(const Unit * unit)
{
    const UnitType * unitType = unit->unitType;
    CloseCombatScore a = {.score = unitType->closeAssaultFactor};

    if ((unit->flags & unit_flag::squad) != 0U)
    {
        a.score +=
            combat_rules::survivors(unit) - ((unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry ? 4 : 2);
    }

    for (int i = 0; std::cmp_less(i, unitType->count); i++)
    {
        if (((unit->flags & unit_flag::shielded) != 0U) && ((unit->disabled_slots & binary::bit(i)) != 0U))
        {
            continue;
        }

        const Weapon * weapon = unitWeapon(unit, i);

        if (weapon == nullptr)
        {
            continue;
        }

        if ((weapon->flags & combat_rules::weaponTrait) != 0U)
        {
            a.score++;
        }

        a.traits |= (weapon->flags >> combat_rules::traitShift) & combat_rules::traitMask;
    }

    if ((unitType->flags & combat_rules::armoured) != 0U)
    {
        a.traits |= 1U;
    }

    if ((unitType->flags & combat_rules::closeCombatTrait) != 0U)
    {
        a.traits |= combat_rules::specialTrait;
    }

    return a;
}

/* Estimates never roll. Resolve the pair of base dice before either trait die, then apply
   each opponent's prior engagements. */
void resolveCloseCombat(const Unit * left, const Unit * right, Random * rng, std::array<CloseCombatScore, 2> & result)
{
    result.front() = closeCombatRating(left);
    result.at(1) = closeCombatRating(right);

    if (rng != nullptr)
    {
        result.front().score += battleDrawAt(rng, "assault_strength:1") % board::dieSides;
        result.at(1).score += battleDrawAt(rng, "assault_strength:2") % board::dieSides;
    }

    for (int i = 0; i < 2; i++)
    {
        if ((result.at(i).traits & 1U) != 0U)
        {
            result.at(i).score +=
                (rng != nullptr)
                    ? 1 + (battleDrawAt(rng, (i != 0) ? "assault_strength:4" : "assault_strength:3") % board::dieSides)
                    : 3;
        }
    }

    for (int i = 0; i < 2; i++)
    {
        for (int j = ((i != 0) ? left : right)->engagements; j > 0; j--)
        {
            result.at(i).score +=
                (rng != nullptr)
                    ? 1 + (battleDrawAt(rng, (i != 0) ? "assault_strength:6" : "assault_strength:5") % board::dieSides)
                    : 3 + binary::parity(j);
        }
    }
}

int closeCombatValue(const Unit * left, const Unit * right)
{
    static constexpr std::array<int, 11> gain = {{0, 2, 8, 16, 27, 41, 58, 72, 83, 91, 97}};

    if (((right->flags & unit_flag::aircraft) != 0U) && (right->altitude > board::elevationStep))
    {
        return -combat_rules::invalidScore;
    }

    std::array<CloseCombatScore, 2> pair{};
    resolveCloseCombat(left, right, nullptr, pair);
    const int weight = pair.front().score + 5 - pair.at(1).score;

    if (weight < 0)
    {
        return 0;
    }

    if (weight > combat_rules::weightLimit)
    {
        return board::percent * right->unitType->price;
    }

    return (right->unitType->price * gain.at(weight)) - (left->unitType->price * gain.at(combat_rules::weightLimit - weight));
}

int coverValue(const Cell * cell)
{
    /* Four index bits reach the adjacent descending-level table. */
    static constexpr std::array<int, 16> cover = {{0, 10, 0, 10, 0, 0, 20, 0, 102, 85, 68, 51, 34, 17, 9, 6}};
    return cover.at(binary::masked(cell->flags, board::setMask));
}

bool weaponReaches(const Weapon * weapon, int distance)
{
    constexpr unsigned limitedRange = 0x20U;
    constexpr int fixedRangeWeapon = 1052;
    constexpr int fixedMinimum = 12;
    const int nearLimit = weapon->key == fixedRangeWeapon ? fixedMinimum : weapon->range / 4;
    const int minimum = (weapon->flags & limitedRange) == 0U ? 0 : nearLimit;
    return (distance >= minimum) && std::cmp_less_equal(distance, weapon->range);
}
