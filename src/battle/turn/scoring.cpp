#include "battle/turn/scoring.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace
{

constexpr int initialDistance = 6;
constexpr int objectiveRadius = 5;
constexpr int objectiveScore = 25;

} // namespace

/* A tie at the closest distance neutralizes the marker. With no eligible unit in range the
   last owner keeps scoring. */
void scoreObjectives(Battlefield & battlefield, std::array<int, 2> & scores)
{
    const Region * region = battleRegion(battlefield);

    for (unsigned i = 0; i < region->objectiveCount; i++)
    {
        int nearest = initialDistance;
        int owner = battlefield.objectiveOwner.at(i);

        for (const Unit & unit : battlefield.allUnits())
        {
            if (!unit.isActive())
            {
                continue;
            }

            const int distance = staggeredDistance(static_cast<int32_t>(region->objectives.at(i).front()),
                                                   static_cast<int32_t>(region->objectives.at(i).at(1)),
                                                   unit.position.x,
                                                   unit.position.y);

            if (distance > objectiveRadius)
            {
                continue;
            }

            const int bucket = static_cast<int>(battlefield.armies.at(unit.armyIndex).armyType != army_type::imperial);

            if (distance < nearest)
            {
                nearest = distance;
                owner = bucket;
            }
            else if ((distance == nearest) && (owner != bucket))
            {
                owner = -1;
            }
        }

        battlefield.objectiveOwner.at(i) = owner;

        if (owner >= 0)
        {
            scores.at(owner) += objectiveScore;
        }
    }
}

namespace
{

bool isBattleOver(const BattleGame & game)
{
    const Battlefield & battlefield = game.battlefield;
    const bool human = std::ranges::any_of(battlefield.armies, &Army::human);
    return ((game.playMode != 0) || !human || isHuman(battlefield, battlefield.currentPlayer)) && !isContested(battlefield);
}

void chargeObjectives(Army & army, const std::array<int, 2> & scores)
{
    army.moraleScore = std::max(0, army.moraleScore - scores.at(army.armyType == army_type::imperial ? 1 : 0));
}

} // namespace

bool scorePhase(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    game.events(battle_event::ScoresSettled{});
    std::array<int, 2> scores = {};
    const auto owners = battlefield.objectiveOwner;
    scoreObjectives(battlefield, scores);

    for (size_t i = 0; i < owners.size(); i++)
    {
        if (owners.at(i) != battlefield.objectiveOwner.at(i))
        {
            game.events(battle_event::ObjectiveTaken{.objective = static_cast<int>(i)});
        }
    }

    for (int armyIndex = 0; (battlefield.review == 0) && (armyIndex < battlefield.armyCount); armyIndex++)
    {
        if ((game.playMode != 0) || (armyIndex == battlefield.currentPlayer))
        {
            chargeObjectives(battlefield.armies.at(armyIndex), scores);
        }
    }

    for (int armyIndex = 0; armyIndex < battlefield.armyCount; armyIndex++)
    {
        clearDefeatedArmy(battlefield, armyIndex);
    }

    if (!isBattleOver(game))
    {
        return true;
    }

    /* Victory interrupts scoring before the new turn is numbered, allowances refreshed or the
       autosave published. */
    battlefield.review = 1;
    const auto * const winner =
        std::ranges::find_if(battlefield.armies, [](const Army & army) { return army.moraleScore != 0; });
    const auto armyIndex = static_cast<int>(winner - battlefield.armies.begin());
    battlefield.battle->awaitingAnswer = false;
    game.events(
        battle_event::BattleDecided{.winner = winner == battlefield.armies.end() ? std::nullopt : std::optional{armyIndex}});
    return !battlefield.battle->awaitingAnswer;
}
