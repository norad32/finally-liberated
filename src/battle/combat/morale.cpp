#include "battle/combat/morale.hpp"
#include "battle/combat/combat_rules.hpp"
#include "battle/combat/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/data.hpp"
#include "fl/runtime.hpp"
#include <algorithm>
#include <cstdint>
#include <span>

namespace
{

constexpr int allyRadius = 10;
constexpr int allyBonus = 50;
constexpr int suppressionRange = 75;

} // namespace

namespace
{

bool hasSupport(const MatchState & session, const Unit & unit)
{
    return std::ranges::any_of(std::span{session.units}.first(session.count),
                               [&unit](const Unit & ally)
                               {
                                   return (ally.side == unit.side) && ((ally.flags & unit_flag::inactive) == 0U) &&
                                          ((ally.unitType->flags & unit_type_flag::moraleSupport) != 0U) &&
                                          (ally.position.y >= 0) && (combat::separation(&unit, &ally) <= allyRadius);
                               });
}

// Two rolls for steadfast units, keeping the better one.
int rollMorale(Dice dice, const Unit & unit)
{
    const int test = combat_rules::lossThreshold + (dice.roll("check_suppression:1") % suppressionRange);

    if ((unit.unitType->flags & unit_type_flag::moraleTrait) == 0U)
    {
        return test;
    }

    return std::max(test, combat_rules::lossThreshold + (dice.roll("check_suppression:2") % suppressionRange));
}

void testMorale(const MatchState & session, Dice dice, Unit & unit, int percent, int losses)
{
    if ((percent > combat_rules::lossThreshold) && hasSupport(session, unit))
    {
        percent -= allyBonus;
    }

    const int test = percent > combat_rules::lossThreshold ? rollMorale(dice, unit) : combat_rules::lossThreshold;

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

void checkSuppression(MatchState & session, Dice dice, int side, int detachment)
{
    int16_t * loss = &session.armies.at(side).losses.at(detachment);
    const int baseline = session.armies.at(side).baseline.at(detachment);
    const int percent = lossPercent(*loss, baseline);
    bool first = true;

    for (Unit & unit : std::span{session.units}.first(session.count))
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
        testMorale(session, dice, unit, percent, *loss);
    }

    /* Use the saved experience level even for rank-zero recruits. */
    const int recovery = baseline * (detachmentExperience(&session, side, detachment) + 1) / 10;
    *loss = first || (recovery > *loss) ? 0 : static_cast<int16_t>(static_cast<unsigned>(*loss - recovery) & ~1U);
}
