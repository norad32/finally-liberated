#include "battle/ai/ai.hpp"
#include "battle/ai/assessment.hpp"
#include "battle/ai/positioning.hpp"
#include "battle/ai/threat.hpp"
#include "battle/movement/route_search.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/search.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <climits>
#include <optional>
#include <tuple>
#include <utility>

namespace
{

constexpr unsigned skipDetachment = detachment_flag::empty | detachment_flag::spent;

int rateUnit(BattleGame & game, Unit & unit)
{
    Battlefield & battlefield = game.battlefield;
    const Assessment result = assessUnit(battlefield, Dice{game.rng}, unit);
    battlefield.ratingOf(unit) = result.rating;
    unit.target = result.target;

    if (result.holds)
    {
        unit.flags |= unit_flag::noOrders;
    }

    if (result.weaponsRated)
    {
        battlefield.battle->bank = 0;
    }

    battlefield.battle->laterTarget = result.laterTarget.value_or(battlefield.battle->laterTarget);
    return result.total;
}

void give(BattleGame & game, const Command & command)
{
    std::ignore = submit(game, command);
}

void hold(BattleGame & game, const Unit & unit)
{
    give(game, battle_command::Hold{.unitIndex = game.battlefield.unitIndex(unit)});
}

void recall(BattleGame & game)
{
    give(game, battle_command::RecallAircraft{});
}

bool move(BattleGame & game, const Unit & unit, Position goal)
{
    return submit(game, battle_command::Move{.unitIndex = game.battlefield.unitIndex(unit), .goal = goal}).has_value();
}

void rateDetachment(BattleGame & game, Battlefield & battlefield, int detachment, Unit *& best, int & total)
{
    for (Unit & unit : battlefield.allUnits())
    {
        if ((unit.side != battlefield.turn) || (unit.detachment != detachment) || unit.detached)
        {
            continue;
        }

        pauseSearch(game);
        findRoute(battlefield, unit, unit.position.x, unit.position.y, true, true);

        /* Restoring projected detachment mates to their live anchors drops the previous step's
           reservation bit. */
        for (Unit & mate : battlefield.allUnits())
        {
            if ((&mate == &unit) || !sameDetachment(unit, mate))
            {
                continue;
            }

            if (!sameTile(mate.position, mate.route.goal))
            {
                mate.reserved = false;
                mate.stripped = false;
            }
        }

        total += rateUnit(game, unit);

        if (battlefield.ratingOf(unit).score > ((best != nullptr) ? battlefield.ratingOf(*best).score : 0))
        {
            best = &unit;
        }
    }
}

void reposition(BattleGame & game, Unit & unit)
{
    const auto tile = chooseTile(game, unit);

    if (!tile)
    {
        return;
    }

    if (!sameTile(*tile, unit.position))
    {
        std::ignore = move(game, unit, *tile);
    }
    else if (!submit(game, battle_command::DigIn{.unitIndex = game.battlefield.unitIndex(unit)}))
    {
        hold(game, unit);
    }
}

void executeOrder(BattleGame & game, Battlefield & battlefield, Battle & battle, Unit & best)
{
    if ((battle.sortie != nullptr) && (battle.sortie->uses == 0))
    {
        recall(game);
        return;
    }

    best.route.count = 0;

    if ((battle.lastUnitIndex == battlefield.selected) && (best.uses == battle.lastUses) &&
        (best.movement == battle.lastMovement))
    {
        hold(game, best);
        recall(game);
        return;
    }

    battle.lastUnitIndex = battlefield.selected;
    battle.lastUses = best.uses;
    battle.lastMovement = best.movement;

    if (&best == battle.sortie)
    {
        rateUnit(game, best);
    }
    else
    {
        recall(game);
    }

    const int action = battlefield.ratingOf(best).action;

    if ((action == ai_order::reposition) && (&best == battle.sortie))
    {
        if (best.target < 0)
        {
            recall(game);
            return;
        }

        targetSight(battlefield.map, best, battlefield.units.at(best.target).position, battlefield.search.influence.data());
        seekCover(battlefield, best);
        const Position goal = best.route.goal;

        if (sameTile(goal, best.position) || !move(game, best, goal))
        {
            recall(game);
        }
    }
    else if (action == ai_order::reposition)
    {
        reposition(game, best);
    }
    else if ((action == ai_order::closeCombat) && (best.target >= 0))
    {
        give(game, battle_command::Charge{.unitIndex = battlefield.unitIndex(best), .target = best.target});
    }
    else if ((action >= ai_order::fire) && (action < ai_order::fire + 4) && (best.target >= 0))
    {
        const battle_command::Fire fire = {
            .unitIndex = battlefield.unitIndex(best),
            .bank = action - ai_order::fire,
            .target = best.target,
        };

        if (!submit(game, fire))
        {
            hold(game, best);
        }
    }
    else
    {
        hold(game, best);
    }
}

// Sequential turns choose the cheapest unlocked detachment, shared turns
// the most expensive. A tie keeps the first detachment in list order.
int chooseDetachment(const Battlefield & battlefield, bool shared)
{
    const auto & cards = battlefield.armies.at(battlefield.turn).cards;
    const auto & flags = battlefield.armies.at(battlefield.turn).detachmentFlags;
    int detachment = -1;
    int price = shared ? 0 : INT_MAX;

    for (int i = 0; i < board::detachmentSlots; i++)
    {
        const auto * card = cards.at(i);

        if ((card == nullptr) || ((flags.at(i) & skipDetachment) != 0U) ||
            (shared ? card->price <= price : card->price >= price))
        {
            continue;
        }

        detachment = i;
        price = card->price;
    }

    return detachment;
}

} // namespace

void aiOrder(BattleGame & game)
{
    Battlefield & battlefield = game.battlefield;
    Battle * battle = battlefield.battle.get();
    battlefield.moveInFormation = false;

    /* Check for opposition before every order. A reaction shot can exhaust the AI's
       points during its own turn. */
    if ((battlefield.review != 0) || !isContested(battlefield))
    {
        give(game, battle_command::EndTurn{});
        return;
    }

    /* Finishing an order restores the default pointer. An early unopposed return leaves the
       outgoing map pointer intact. */
    game.events(battle_event::AiDecides{});

    if ((battle->sortie != nullptr) && battle->sortie->detached)
    {
        battle->sortie = nullptr;
    }

    enemySight(battlefield, battlefield.turn, battlefield.search.influence.data());
    battlefield.search.pressure = threatPressure(battlefield, battlefield.turn, battlefield.search.influence.data());
    const bool shared = game.sharedTurn != 0;
    const bool committed = shared && (battlefield.actionMode == 1);
    const int detachment =
        committed ? battlefield.units.at(battlefield.selected).detachment : chooseDetachment(battlefield, shared);

    if (detachment < 0)
    {
        recall(game);
        give(game, battle_command::EndTurn{});
        return;
    }

    Unit * best = nullptr;
    int total = 0;

    rateDetachment(game, battlefield, detachment, best, total);

    if ((total <= 0) && !committed)
    {
        give(game, battle_command::FinishDetachment{.detachment = detachment});
        return;
    }

    if (best == nullptr)
    {
        if (battle->sortie == nullptr)
        {
            give(game, battle_command::CallAircraft{});
        }

        best = battle->sortie;

        if (best == nullptr)
        {
            give(game, battle_command::EndTurn{});
            return;
        }
    }

    battlefield.selected = battlefield.unitIndex(*best);
    battle->noSelection = false;

    executeOrder(game, battlefield, *battle, *best);
}
