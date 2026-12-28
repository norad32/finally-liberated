#include "battle/combat/morale.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/separation.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>

namespace
{

constexpr int allyRadius = 10;
constexpr int allyBonus = 50;
constexpr int suppressionRange = 75;

bool hasSupport(const Battlefield & battlefield, const Unit & unit)
{
    return std::ranges::any_of(battlefield.allUnits(),
                               [&unit](const Unit & ally)
                               {
                                   return (ally.side == unit.side) && ally.isActive() &&
                                          ((ally.unitType->flags & unit_type_flag::moraleSupport) != 0U) &&
                                          (ally.position.y >= 0) && (combat::separation(unit, ally) <= allyRadius);
                               });
}

// Two rolls for steadfast units, keeping the better one.
int rollMorale(Dice dice, const Unit & unit)
{
    const int test = combat::lossThreshold + (dice.roll("check_suppression:1") % suppressionRange);

    if ((unit.unitType->flags & unit_type_flag::moraleTrait) == 0U)
    {
        return test;
    }

    return std::max(test, combat::lossThreshold + (dice.roll("check_suppression:2") % suppressionRange));
}

void testMorale(const Battlefield & battlefield, Dice dice, Unit & unit, int percent, int losses)
{
    if ((percent > combat::lossThreshold) && hasSupport(battlefield, unit))
    {
        percent -= allyBonus;
    }

    const int test = percent > combat::lossThreshold ? rollMorale(dice, unit) : combat::lossThreshold;

    if (test >= percent)
    {
        unit.flags &= ~unit_flag::retreating;
    }
    else if (binary::parity(losses) != 0)
    {
        unit.flags |= unit_flag::retreating;
    }
}

} // namespace

void checkSuppression(Battlefield & battlefield, Dice dice, int side, int detachment)
{
    int16_t * loss = &battlefield.armies.at(side).losses.at(detachment);
    const int baseline = battlefield.armies.at(side).baseline.at(detachment);
    const int percent = lossPercent(*loss, baseline);
    bool first = true;

    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.side != side) || (unit.detachment != detachment) || unit.detached)
        {
            continue;
        }

        if (first && ((unit.unitType->flags & unit_type_flag::strikeCraft) != 0U))
        {
            *loss = 0;
            return;
        }

        first = false;
        testMorale(battlefield, dice, unit, percent, *loss);
    }

    /* Use the saved experience level even for rank-zero recruits. */
    const int recovery = baseline * (detachmentExperience(battlefield, side, detachment) + 1) / 10;
    *loss = first || (recovery > *loss) ? 0 : static_cast<int16_t>(static_cast<unsigned>(*loss - recovery) & ~1U);
}
