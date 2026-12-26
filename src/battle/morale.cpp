#include "battle/combat_rules.hpp"
#include "battle/roll.hpp"
#include "battle/targeting.hpp"
#include "fl/battle.hpp"
#include "fl/battle/combat_rules.hpp"
#include "fl/data.hpp"
#include "fl/game.hpp"
#include <algorithm>
#include <cstdint>
#include <span>

namespace combat_rules
{

constexpr unsigned moraleSupport = 0x20000000U;
constexpr int allyRadius = 10;
constexpr int allyBonus = 50;
constexpr int suppressionRange = 75;
constexpr unsigned moraleTrait = 0x20000U;

} // namespace combat_rules

namespace
{

bool hasSupport(const Session & session, const Unit & unit)
{
    return std::ranges::any_of(std::span{session.units}.first(session.count),
                               [&unit](const Unit & ally)
                               {
                                   return (ally.side == unit.side) && ((ally.flags & unit_flag::inactive) == 0U) &&
                                          ((ally.unitType->flags & combat_rules::moraleSupport) != 0U) &&
                                          (ally.position.y >= 0) &&
                                          (combat::separation(&unit, &ally) <= combat_rules::allyRadius);
                               });
}

// Two rolls for steadfast units, keeping the better one.
int rollMorale(Game & game, const Unit & unit)
{
    const int test = combat_rules::lossThreshold + (combat::roll(game, "check_suppression:1") % combat_rules::suppressionRange);

    if ((unit.unitType->flags & combat_rules::moraleTrait) == 0U)
    {
        return test;
    }

    return std::max(test,
                    combat_rules::lossThreshold + (combat::roll(game, "check_suppression:2") % combat_rules::suppressionRange));
}

void testMorale(Game & game, Unit & unit, int percent, int losses)
{
    if ((percent > combat_rules::lossThreshold) && hasSupport(game.session, unit))
    {
        percent -= combat_rules::allyBonus;
    }

    const int test = percent > combat_rules::lossThreshold ? rollMorale(game, unit) : combat_rules::lossThreshold;

    if (test >= percent)
    {
        unit.flags &= ~combat_rules::retreating;
    }
    else if (binary::parity(losses) != 0)
    {
        unit.flags |= combat_rules::retreating;
    }
}

} // namespace

void checkSuppression(Game * game, int side, int detachment)
{
    Session * session = &game->session;
    int16_t * loss = &session->armies.at(side).losses.at(detachment);
    const int baseline = session->armies.at(side).baseline.at(detachment);
    const int percent = lossPercent(*loss, baseline);
    bool first = true;

    for (Unit & unit : std::span{session->units}.first(session->count))
    {
        if ((unit.side != side) || (unit.detachment != detachment) || unit.detached)
        {
            continue;
        }

        if (first && ((unit.unitType->flags & combat_rules::singleShot) != 0U))
        {
            *loss = 0;
            return;
        }

        first = false;
        testMorale(*game, unit, percent, *loss);
    }

    /* Use the saved experience level even for rank-zero recruits. */
    const int recovery = baseline * (detachmentExperience(session, side, detachment) + 1) / 10;
    *loss = first || (recovery > *loss) ? 0 : static_cast<int16_t>(static_cast<unsigned>(*loss - recovery) & ~1U);
}
