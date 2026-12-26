#include "fl/battle/command.hpp"
#include "fl/battle.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle/weapons.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/session.hpp"
#include <cstddef>
#include <expected>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>

namespace
{

using Result = std::expected<void, Rejection>;

Result require(bool accepted, Rejection reason)
{
    return accepted ? Result{} : std::unexpected{reason};
}

bool canOrder(const Session & session, int unitIndex)
{
    return (unitIndex >= 0) && (unitIndex < session.count) && (session.units.at(unitIndex).side == session.turn);
}

Unit & select(Session & session, int unitIndex)
{
    session.selected = unitIndex;
    return session.units.at(unitIndex);
}

void keepMoves(Session & session)
{
    for (Unit & unit : std::span{session.units}.first(static_cast<size_t>(session.count)))
    {
        unit.undo.valid = false;
    }
}

void finishUnit(Session & session, Unit & unit)
{
    unit.flags |= unit_flag::cargo;
    keepMoves(session);
}

Result carryOut(Game & game, const battle_command::Move & move)
{
    select(game.session, move.unitIndex);
    game.session.moveInFormation = move.inFormation;
    return require(issueOrder(&game, move.goal.x, move.goal.y), Rejection::Refused);
}

Result carryOut(Game & game, const battle_command::Fire & fire)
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

Result carryOut(Game & game, const battle_command::FireAtTile & fire)
{
    select(game.session, fire.unitIndex);
    game.session.battle->bank = fire.bank;
    return require(fireCell(&game, fire.tile), Rejection::Refused);
}

Result carryOut(Game & game, const battle_command::Charge & charge)
{
    if ((charge.target < 0) || (charge.target >= game.session.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    chargeTarget(&game, &select(game.session, charge.unitIndex), &game.session.units.at(charge.target));
    return {};
}

Result carryOut(Game & game, const battle_command::ChangeAltitude & order)
{
    return require(adjustFlight(&game, &select(game.session, order.unitIndex), order.change), Rejection::Refused);
}

Result carryOut(Game & game, const battle_command::Face & face)
{
    select(game.session, face.unitIndex).position.facing = board::standing(face.heading);
    return {};
}

Result carryOut(Game & game, const battle_command::DigIn & order)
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

Result carryOut(Game & game, const battle_command::Hold & hold)
{
    finishUnit(game.session, select(game.session, hold.unitIndex));
    return {};
}

Result carryOut(Game & game, const battle_command::Embark & order)
{
    if (!canOrder(game.session, order.transport))
    {
        return std::unexpected{Rejection::NoTransport};
    }

    return embark(&game.session, &select(game.session, order.unitIndex), &game.session.units.at(order.transport));
}

Result carryOut(Game & game, const battle_command::Disembark & order)
{
    Unit & transport = select(game.session, order.unitIndex);

    if (!disembark(&game.session, &transport))
    {
        return std::unexpected{Rejection::NoPassengers};
    }

    transport.undo.valid = false;
    return {};
}

Result carryOut(Game & game, const battle_command::Undo & undo)
{
    if (!select(game.session, undo.unitIndex).undo.valid)
    {
        return std::unexpected{Rejection::NothingToUndo};
    }

    game.session.moveInFormation = undo.inFormation;
    undoOrder(&game);
    return {};
}

Result carryOut(Game & game, const battle_command::KeepMoves & /*order*/)
{
    keepMoves(game.session);
    return {};
}

Result carryOut(Game & game, const battle_command::CallAircraft & /*order*/)
{
    Session & session = game.session;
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

Result carryOut(Game & game, const battle_command::RecallAircraft & /*order*/)
{
    Session & session = game.session;
    Battle & battle = *session.battle;

    if (battle.priorSelection < 0)
    {
        return std::unexpected{Rejection::NoAircraft};
    }

    air_support::recall(&session);
    const Unit & unit = select(session, std::exchange(battle.priorSelection, -1));
    battle.no_selection = unit.detached;

    if (!unit.detached)
    {
        battle.bank = weapon_bank::selection(unit.uses);
    }

    return {};
}

Result carryOut(Game & game, const battle_command::EndTurn & /*order*/)
{
    endPlayerTurn(&game);
    return {};
}

// These are also possible while the finished battle is being reviewed.
template <class Order>
constexpr bool allowedInReview =
    std::is_same_v<Order, battle_command::KeepMoves> || std::is_same_v<Order, battle_command::RecallAircraft> ||
    std::is_same_v<Order, battle_command::EndTurn>;

} // namespace

std::expected<void, Rejection> submit(Game & game, const Command & command)
{
    const Session & session = game.session;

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

            // Selecting another unit recalls the aircraft in any phase.
            if (!std::is_same_v<Order, battle_command::RecallAircraft> && !session.battle->phase.idle())
            {
                return std::unexpected{Rejection::Busy};
            }

            if constexpr (requires { order.unitIndex; })
            {
                if (!canOrder(session, order.unitIndex))
                {
                    return std::unexpected{Rejection::WrongUnit};
                }
            }

            return carryOut(game, order);
        },
        command);
}
