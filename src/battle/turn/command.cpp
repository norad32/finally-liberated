#include "fl/battle/command.hpp"
#include "battle/ai/ai.hpp"
#include "battle/combat/firing.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/movement/orders.hpp"
#include "battle/turn/selection.hpp"
#include "battle/turn/turn.hpp"
#include "fl/battle.hpp"
#include "fl/battle/ai.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/attack.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/match.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/turn.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/io/catalog.hpp"
#include "fl/runtime.hpp"
#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <utility>
#include <variant>

namespace
{

using Result = std::expected<void, Rejection>;

Result require(bool accepted, Rejection reason)
{
    return accepted ? Result{} : std::unexpected{reason};
}

bool canOrder(const MatchState & session, int unitIndex)
{
    return (unitIndex >= 0) && (unitIndex < session.count) && (session.units.at(unitIndex).side == session.turn) &&
           !session.units.at(unitIndex).detached;
}

Unit & select(MatchState & session, int unitIndex)
{
    session.selected = unitIndex;
    return session.units.at(unitIndex);
}

void keepMoves(MatchState & session)
{
    for (Unit & unit : std::span{session.units}.first(static_cast<size_t>(session.count)))
    {
        unit.undo.valid = false;
    }
}

void finishUnit(MatchState & session, Unit & unit)
{
    unit.flags |= unit_flag::cargo;
    keepMoves(session);
}

Result carryOut(BattleGame & game, const battle_command::Move & move)
{
    select(game.session, move.unitIndex);
    const bool before = std::exchange(game.session.moveInFormation, move.inFormation);

    if (!issueOrder(&game, move.goal.x, move.goal.y))
    {
        game.session.moveInFormation = before;
        return std::unexpected{Rejection::Refused};
    }

    return {};
}

Result carryOut(BattleGame & game, const battle_command::Fire & fire)
{
    Unit & unit = select(game.session, fire.unitIndex);
    game.session.battle->bank = fire.bank;

    if (fire.target == battle_command::Fire::chooseTarget)
    {
        return require(fireSelected(&game, "battle_dispatch:2"), Rejection::Refused);
    }

    if (fire.target >= game.session.count)
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    unit.target = fire.target;
    return require(fireSelected(&game, "battle_input:1"), Rejection::Refused);
}

Result carryOut(BattleGame & game, const battle_command::FireAtTile & fire)
{
    select(game.session, fire.unitIndex);
    game.session.battle->bank = fire.bank;
    return require(fireCell(&game, fire.tile), Rejection::Refused);
}

Result carryOut(BattleGame & game, const battle_command::Charge & charge)
{
    if ((charge.target < 0) || (charge.target >= game.session.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    chargeTarget(&game, &select(game.session, charge.unitIndex), &game.session.units.at(charge.target));
    return {};
}

Result carryOut(BattleGame & game, const battle_command::ChangeAltitude & order)
{
    return require(adjustFlight(&game, &select(game.session, order.unitIndex), order.change), Rejection::Refused);
}

Result carryOut(BattleGame & game, const battle_command::Face & face)
{
    select(game.session, face.unitIndex).position.facing = board::standing(face.heading);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::DigIn & order)
{
    Unit & unit = select(game.session, order.unitIndex);
    const DigInResult result = digIn(game, unit);

    if (result != DigInResult::Started)
    {
        return std::unexpected{result == DigInResult::WrongGround ? Rejection::WrongGround : Rejection::Refused};
    }

    finishUnit(game.session, unit);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::Hold & hold)
{
    finishUnit(game.session, select(game.session, hold.unitIndex));
    return {};
}

Result carryOut(BattleGame & game, const battle_command::Embark & order)
{
    if (!canOrder(game.session, order.transport))
    {
        return std::unexpected{Rejection::NoTransport};
    }

    return embark(&game.session, &select(game.session, order.unitIndex), &game.session.units.at(order.transport));
}

Result carryOut(BattleGame & game, const battle_command::Disembark & order)
{
    Unit & transport = select(game.session, order.unitIndex);

    if (!disembark(&game.session, &transport))
    {
        return std::unexpected{Rejection::NoPassengers};
    }

    transport.undo.valid = false;
    return {};
}

Result carryOut(BattleGame & game, const battle_command::Undo & undo)
{
    if (!select(game.session, undo.unitIndex).undo.valid)
    {
        return std::unexpected{Rejection::NothingToUndo};
    }

    game.session.moveInFormation = undo.inFormation;
    undoOrder(&game);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::Select & order)
{
    MatchState & session = game.session;
    const Unit & unit = session.units.at(order.unitIndex);

    if ((session.armies.at(unit.side).detachmentFlags.at(unit.detachment) & detachment_flag::spent) != 0U)
    {
        return std::unexpected{Rejection::Refused};
    }

    session.selected = order.unitIndex;
    session.battle->bank = weapon_bank::selection(unit.uses);
    aimSelected(game);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::SelectNext & /*order*/)
{
    keepMoves(game.session);
    cycleUnit(&game, game.session.selected);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::CycleTarget & order)
{
    game.session.battle->bank = order.bank;
    chooseTarget(&game.session, &select(game.session, order.unitIndex), true);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::SwitchMount & order)
{
    Unit & unit = select(game.session, order.unitIndex);
    const auto & mount = unit.unitType->mount;

    if (mount.at(1) <= mount.front() + 1)
    {
        return std::unexpected{Rejection::Refused};
    }

    unit.flags ^= unit_flag::alternateBank;
    return {};
}

Result carryOut(BattleGame & game, const battle_command::CallAircraft & /*order*/)
{
    MatchState & session = game.session;
    Battle & battle = *session.battle;

    if (battle.strikeUsed && (game.shared_turn != 0))
    {
        return std::unexpected{Rejection::StrikeUsed};
    }

    Unit * aircraft = air_support::launchAircraft(&game);

    if (aircraft == nullptr)
    {
        return std::unexpected{Rejection::NoAircraft};
    }

    battle.priorSelection = session.selected;
    battle.sortie = aircraft;
    battle.strikeUsed = true;
    battle.no_selection = false;
    session.selected = session.unitIndex(aircraft);
    battle.bank = weapon_bank::selection(aircraft->uses);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::RecallAircraft & /*order*/)
{
    return require(air_support::endStrike(game), Rejection::NoAircraft);
}

Result carryOut(BattleGame & game, const battle_command::EndTurn & /*order*/)
{
    endPlayerTurn(&game);
    return {};
}

Result carryOut(BattleGame & game, const battle_command::FinishDetachment & order)
{
    auto & flags = game.session.armies.at(game.session.turn).detachmentFlags;

    if ((order.detachment < 0) || std::cmp_greater_equal(order.detachment, flags.size()))
    {
        return std::unexpected{Rejection::Refused};
    }

    flags.at(order.detachment) |= detachment_flag::spent;
    return {};
}

void restoreOccupancy(MatchState & session)
{
    // Route searches strip map tags. Restore occupancy before accepting orders.
    for (auto & unit : std::span{session.units}.first(session.count))
    {
        unit.stripped = false;

        if (unit.route.turning && (unit.route.count != 0) && !unit.route.active)
        {
            unit.reserved = false;
        }
    }
}

Result carryOut(BattleGame & game, const battle_command::StartTurn & /*order*/)
{
    MatchState & session = game.session;
    Battle & battle = *session.battle;

    if (!battle.awaitingStart)
    {
        return std::unexpected{Rejection::Refused};
    }

    battle.awaitingStart = false;
    battle.phase.rest();
    game.events(battle_event::TurnStarted{});

    if (!isHuman(session, session.turn))
    {
        return {};
    }

    session.owner = session.turn;
    restoreOccupancy(session);
    const int first = eligibleUnit(&session, -1, game.shared_turn != 0);
    battle.no_selection = first < 0;

    if (first >= 0)
    {
        battle.bank = weapon_bank::selection(select(session, first).uses);
        aimSelected(game);
    }

    return {};
}

Result carryOut(BattleGame & game, const battle_command::SetSpeed & order)
{
    if ((order.speed < 1) || (order.speed > battle_command::SetSpeed::fastest))
    {
        return std::unexpected{Rejection::Refused};
    }

    game.session.battle->speed = order.speed;
    return {};
}

// The computer's orders, where they differ from the player's.
Result carryOutForAi(BattleGame & game, const battle_command::Move & move)
{
    return require(aiMove(&game, &select(game.session, move.unitIndex), move.goal.x, move.goal.y), Rejection::Refused);
}

Result carryOutForAi(BattleGame & game, const battle_command::Fire & fire)
{
    MatchState & session = game.session;

    if ((fire.target < 0) || (fire.target >= session.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    Unit & unit = select(session, fire.unitIndex);
    session.battle->bank = fire.bank;
    return require(fireBank(&game, &unit, &session.units.at(fire.target), fire.bank, false), Rejection::Refused);
}

Result carryOutForAi(BattleGame & game, const battle_command::Hold & hold)
{
    select(game.session, hold.unitIndex).flags |= unit_flag::cargo;
    return {};
}

Result carryOutForAi(BattleGame & game, const battle_command::DigIn & order)
{
    Unit & unit = select(game.session, order.unitIndex);
    const bool infantry = (unit.unitType->flags & unit_type_flag::kindMask) == unit_type_flag::infantry;

    if (!infantry || unit.dugIn || (unit.movement < unit.unitType->speed))
    {
        return std::unexpected{Rejection::Refused};
    }

    if (!canDigIn(&game.session.map, unit.position.x, unit.position.y))
    {
        return std::unexpected{Rejection::WrongGround};
    }

    unit.digging = true;
    scatterSquadMembers(game.session, unit, CosmeticRandom{game.rng});
    unit.movement = 0;
    game.session.action_mode = 1;
    return {};
}

Result carryOutForAi(BattleGame & game, const battle_command::CallAircraft & /*order*/)
{
    Battle & battle = *game.session.battle;
    const bool shared = game.shared_turn != 0;

    if (shared && battle.strikeUsed)
    {
        return std::unexpected{Rejection::StrikeUsed};
    }

    battle.sortie = air_support::launchAircraft(&game);
    battle.strikeUsed = shared && (battle.sortie != nullptr);
    return require(battle.sortie != nullptr, Rejection::NoAircraft);
}

Result carryOutForAi(BattleGame & game, const battle_command::RecallAircraft & /*order*/)
{
    const bool flying = game.session.battle->sortie != nullptr;
    air_support::recall(&game.session);
    return require(flying, Rejection::NoAircraft);
}

Result carryOutForAi(BattleGame & game, const battle_command::EndTurn & /*order*/)
{
    advancePlayer(&game);
    return {};
}

template <class Order>
constexpr bool allowedInReview = requires { Order::allowedInReview; };

template <class Order>
constexpr bool allowedWhileBusy = requires { Order::allowedWhileBusy; };

Result validate(const MatchState & session, const Command & command)
{
    if (!session.battle)
    {
        return std::unexpected{Rejection::BattleOver};
    }

    return std::visit(
        [&]<class Order>(const Order & order) -> Result
        {
            if (!allowedInReview<Order> && (session.review != 0))
            {
                return std::unexpected{Rejection::BattleOver};
            }

            // Game::searchStep can end a phase or start a new one while the computer searches.
            const bool busy = isHuman(session, session.turn) && !session.battle->phase.idle();

            if (!allowedWhileBusy<Order> && busy)
            {
                return std::unexpected{Rejection::Busy};
            }

            if constexpr (requires { order.unitIndex; })
            {
                return require(canOrder(session, order.unitIndex), Rejection::WrongUnit);
            }

            return {};
        },
        command);
}

} // namespace

std::expected<void, Rejection> submit(BattleGame & game, const Command & command)
{
    const MatchState & session = game.session;

    if (const Result valid = validate(session, command); !valid)
    {
        return valid;
    }

    const uint32_t step = session.battle->step;
    const uint64_t before = game.commandLog != nullptr ? stateHash(session, game.rng) : 0;
    // The computer gives the same orders again during playback.
    const bool byPlayer = isHuman(session, session.turn) || std::holds_alternative<battle_command::StartTurn>(command);

    const Result result = std::visit(
        [&](const auto & order) -> Result
        {
            if constexpr (requires { carryOutForAi(game, order); })
            {
                if (!isHuman(session, session.turn))
                {
                    return carryOutForAi(game, order);
                }
            }

            return carryOut(game, order);
        },
        command);

    if (byPlayer && (game.commandLog != nullptr))
    {
        // A refused order can still change something, for example the unit's target.
        if (const uint64_t after = stateHash(session, game.rng); result || (after != before))
        {
            game.commandLog->push_back({.step = step, .command = command, .hash = after});
        }
    }

    return result;
}
