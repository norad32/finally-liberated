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
constexpr int objectivePoints = 25;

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

            const int bucket = static_cast<int>(battlefield.armies.at(unit.side).faction != faction_id::imperial);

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
            scores.at(owner) += objectivePoints;
        }
    }
}

namespace
{

// During a turn of the AI, the battle goes on until a human's turn starts.
bool isBattleOver(const BattleGame & game)
{
    const Battlefield & battlefield = game.battlefield;
    const bool human = std::ranges::any_of(battlefield.armies, &Army::human);
    return ((game.sharedTurn != 0) || !human || isHuman(battlefield, battlefield.turn)) && !isContested(battlefield);
}

// An army pays for the objectives that its enemies hold.
void chargeObjectives(Army & army, const std::array<int, 2> & scores)
{
    army.points = std::max(0, army.points - scores.at(army.faction == faction_id::imperial ? 1 : 0));
}

} // namespace

// False while the victory prompt is open. Closing it finishes the round.
bool scoreTurn(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    // The result dialog covers the old panel until the next refresh.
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

    for (int side = 0; (battlefield.review == 0) && (side < battlefield.armyCount); side++)
    {
        if ((game.sharedTurn != 0) || (side == battlefield.turn))
        {
            chargeObjectives(battlefield.armies.at(side), scores);
        }
    }

    for (int side = 0; side < battlefield.armyCount; side++)
    {
        clearDefeatedArmy(battlefield, side);
    }

    if (!isBattleOver(game))
    {
        return true;
    }

    /* Victory interrupts scoring before the new round is numbered, allowances refreshed or the
       autosave published. */
    battlefield.review = 1;
    const auto * const winner = std::ranges::find_if(battlefield.armies, [](const Army & army) { return army.points != 0; });
    const auto side = static_cast<int>(winner - battlefield.armies.begin());
    battlefield.battle->awaitingAnswer = false;
    game.events(battle_event::BattleDecided{.winner = winner == battlefield.armies.end() ? std::nullopt : std::optional{side}});
    return !battlefield.battle->awaitingAnswer;
}
