#include "battle/combat/tower_power.hpp"
#include "battle/combat/separation.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <functional>
#include <optional>

namespace
{

constexpr int range = 7;
constexpr int choices = 5;
constexpr int safePower = 39;

int powerOf(Dice dice, const Unit & ally)
{
    if (ally.isSquad())
    {
        return 2;
    }

    if ((ally.flags & unit_flag::multipleHits) != 0U)
    {
        return 1;
    }

    return ally.isTitan() ? 1 + (dice.roll("special_parameters:1") % choices) : 0;
}

} // namespace

std::optional<combat::TowerPower> combat::towerPower(const Battlefield & battlefield,
                                                     Dice dice,
                                                     const Unit & tower,
                                                     const std::function<void(const Unit &)> & charged)
{
    int power = 0;

    for (const Unit & ally : battlefield.allUnits())
    {
        if (hostile(battlefield, ally.armyIndex, tower.armyIndex) || !ally.isActive())
        {
            continue;
        }

        const int distance = combat::separation(ally, tower);

        if ((distance == 0) || (distance >= range))
        {
            continue;
        }

        power += powerOf(dice, ally);

        if (charged)
        {
            charged(ally);
        }
    }

    if ((power > safePower) && (dice.roll("special_parameters:3") % choices == 0))
    {
        return std::nullopt;
    }

    constexpr int tierWidth = 10;
    constexpr int peakTier = 5;
    constexpr int strengthStep = 20;
    constexpr int highShots = 6;
    constexpr int peakShots = 8;
    // As in the original, a tower without any power is as strong as one in the second tier.
    const int tier = power == 0 ? 2 : std::min(peakTier, 1 + ((power - 1) / tierWidth));
    int shots = tier;

    if (tier == peakTier)
    {
        shots = power <= peakTier * tierWidth ? highShots : peakShots;
    }

    return TowerPower{
        .shots = shots,
        .chance = tower.unitType->baseHitChance.front() / peakTier * tier,
        .strength = strengthStep * (tier + 1),
    };
}
