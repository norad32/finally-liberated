#include "fl/battle/battle_order.hpp"
#include "battle/combat/targeting.hpp"
#include "battle/movement/altitude.hpp"
#include "battle/movement/motion.hpp"
#include "battle/movement/orders.hpp"
#include "battle/turn/air_support.hpp"
#include "battle/units/undo.hpp"
#include "battle/weapons/firing.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <cstdint>
#include <expected>
#include <utility>
#include <variant>

namespace
{

using Result = std::expected<void, Rejection>;

Result require(bool accepted, Rejection reason)
{
    return accepted ? Result{} : std::unexpected{reason};
}

bool canOrder(const Battlefield & battlefield, int unitIndex)
{
    return (unitIndex >= 0) && (unitIndex < battlefield.count) &&
           (battlefield.units.at(unitIndex).armyIndex == battlefield.currentPlayer) &&
           !battlefield.units.at(unitIndex).detached;
}

Unit & select(Battlefield & battlefield, int unitIndex)
{
    if (unitIndex != battlefield.selected)
    {
        cancelUndo(battlefield);
    }

    battlefield.selected = unitIndex;
    return battlefield.units.at(unitIndex);
}

void finishUnit(Battlefield & battlefield, Unit & unit)
{
    unit.flags |= unit_flag::done;
    cancelUndo(battlefield);
}

Result carryOut(BattleGame & game, const battle_order::Move & move)
{
    select(game.battlefield, move.unitIndex);
    const bool before = std::exchange(game.battlefield.moveInFormation, move.inFormation);

    if (!issueOrder(game, move.goal.x, move.goal.y))
    {
        game.battlefield.moveInFormation = before;
        return std::unexpected{Rejection::Refused};
    }

    return {};
}

Result fired(BattleGame & game, int priorFacing, bool accepted)
{
    rotateSquadToFire(game, priorFacing);
    return require(accepted, Rejection::Refused);
}

Result carryOut(BattleGame & game, const battle_order::Fire & fire)
{
    Unit & unit = select(game.battlefield, fire.unitIndex);
    const int facing = board::facing(unitFrame(unit));
    game.battlefield.battle->bank = fire.bank;

    if (fire.target == battle_order::Fire::chooseTarget)
    {
        return fired(game, facing, fireSelected(game, "battle_dispatch:2"));
    }

    if ((fire.target < 0) || (fire.target >= game.battlefield.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    unit.target = fire.target;
    return fired(game, facing, fireSelected(game, "battle_input:1"));
}

Result carryOut(BattleGame & game, const battle_order::FireAtLocation & fire)
{
    const int facing = board::facing(unitFrame(select(game.battlefield, fire.unitIndex)));
    game.battlefield.battle->bank = fire.bank;
    return fired(game, facing, fireAtLocation(game, fire.tile));
}

Result carryOut(BattleGame & game, const battle_order::Charge & charge)
{
    if ((charge.target < 0) || (charge.target >= game.battlefield.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    chargeTarget(game, select(game.battlefield, charge.unitIndex), game.battlefield.units.at(charge.target));
    return {};
}

Result carryOut(BattleGame & game, const battle_order::ChangeAltitude & order)
{
    return require(adjustFlight(game, select(game.battlefield, order.unitIndex), order.change), Rejection::Refused);
}

Result carryOut(BattleGame & game, const battle_order::Face & face)
{
    if ((face.facing < 0) || (face.facing >= board::directions))
    {
        return std::unexpected{Rejection::Refused};
    }

    // After Snap Fire a vehicle can still be driving to its next tile.
    if (const Unit & vehicle = game.battlefield.units.at(face.unitIndex); vehicle.route.active && !vehicle.isSquad())
    {
        return std::unexpected{Rejection::Busy};
    }

    Unit & unit = select(game.battlefield, face.unitIndex);
    unit.position.facing = board::standing(face.facing);
    positionSquadMembers(game, unit);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::Entrench & order)
{
    Unit & unit = select(game.battlefield, order.unitIndex);

    switch (entrench(game, unit))
    {
        case EntrenchResult::Started:
            break;

        case EntrenchResult::Refused:
            return std::unexpected{Rejection::Refused};

        case EntrenchResult::WrongGround:
            return std::unexpected{Rejection::WrongGround};

        case EntrenchResult::TooTired:
            return std::unexpected{Rejection::TooTired};
    }

    game.battlefield.detachmentActivated = 1;
    finishUnit(game.battlefield, unit);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::Unentrench & order)
{
    if (!unentrench(game, select(game.battlefield, order.unitIndex)))
    {
        return std::unexpected{Rejection::Refused};
    }

    game.battlefield.detachmentActivated = 1;
    return {};
}

Result carryOut(BattleGame & game, const battle_order::MarkUnitDone & order)
{
    finishUnit(game.battlefield, select(game.battlefield, order.unitIndex));
    return {};
}

Result carryOut(BattleGame & game, const battle_order::Embark & order)
{
    if (!canOrder(game.battlefield, order.transport))
    {
        return std::unexpected{Rejection::NoTransport};
    }

    const Result result =
        embark(game.battlefield, select(game.battlefield, order.unitIndex), game.battlefield.units.at(order.transport));

    if (result)
    {
        cancelUndo(game.battlefield);
    }

    return result;
}

Result carryOut(BattleGame & game, const battle_order::Disembark & order)
{
    Unit & transport = select(game.battlefield, order.unitIndex);

    if (!disembark(game.battlefield, transport))
    {
        return std::unexpected{Rejection::NoPassengers};
    }

    transport.undo.valid = false;
    return {};
}

Result carryOut(BattleGame & game, const battle_order::Undo & undo)
{
    if (!select(game.battlefield, undo.unitIndex).undo.valid)
    {
        return std::unexpected{Rejection::NothingToUndo};
    }

    undoOrder(game);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::Select & order)
{
    Battlefield & battlefield = game.battlefield;
    const Unit & unit = battlefield.units.at(order.unitIndex);

    if ((battlefield.armies.at(unit.armyIndex).detachmentFlags.at(unit.detachment) & detachment_flag::done) != 0U)
    {
        return std::unexpected{Rejection::Refused};
    }

    cancelUndo(battlefield);
    battlefield.selected = order.unitIndex;
    battlefield.battle->bank = weapon_bank::selection(unit.shotsRemaining);
    aimSelected(game);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::CycleUnit & /*order*/)
{
    cancelUndo(game.battlefield);
    cycleUnit(game, game.battlefield.selected);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::CycleTarget & order)
{
    game.battlefield.battle->bank = order.bank;
    chooseTarget(game.battlefield, select(game.battlefield, order.unitIndex), true);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::SwitchWeaponSlot & order)
{
    Unit & unit = select(game.battlefield, order.unitIndex);
    const auto & lastBankStarts = unit.unitType->lastBankStarts;

    if (lastBankStarts.at(1) <= lastBankStarts.front() + 1)
    {
        return std::unexpected{Rejection::Refused};
    }

    unit.flags ^= unit_flag::alternateWeaponSlot;
    return {};
}

Result carryOut(BattleGame & game, const battle_order::CallAirStrike & /*order*/)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;

    if (battle.airStrikeUsed && (game.playMode != 0))
    {
        return std::unexpected{Rejection::AirStrikeUsed};
    }

    Unit * flyer = air_support::launchFlyer(game);

    if (flyer == nullptr)
    {
        return std::unexpected{Rejection::NoFlyer};
    }

    battle.priorSelection = battlefield.selected;
    battle.airStrikeUnit = flyer;
    battle.airStrikeUsed = true;
    battle.noSelection = false;
    battlefield.selected = battlefield.unitIndex(*flyer);
    battle.bank = weapon_bank::selection(flyer->shotsRemaining);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::RecallAirStrike & /*order*/)
{
    return require(air_support::endAirStrike(game), Rejection::NoFlyer);
}

Result carryOut(BattleGame & game, const battle_order::EndPhase & /*order*/)
{
    endPlayerPhase(game);
    return {};
}

Result carryOut(BattleGame & game, const battle_order::FinishDetachment & order)
{
    auto & flags = game.battlefield.armies.at(game.battlefield.currentPlayer).detachmentFlags;

    if ((order.detachment < 0) || std::cmp_greater_equal(order.detachment, flags.size()))
    {
        return std::unexpected{Rejection::Refused};
    }

    flags.at(order.detachment) |= detachment_flag::done;
    return {};
}

void restoreOccupancy(Battlefield & battlefield)
{
    // Route searches strip map tags. Restore occupancy before accepting orders.
    for (auto & unit : battlefield.allUnits())
    {
        unit.stripped = false;

        if (unit.route.rotating && (unit.route.count != 0) && !unit.route.active)
        {
            unit.reserved = false;
        }
    }
}

Result carryOut(BattleGame & game, const battle_order::StartPhase & /*order*/)
{
    Battlefield & battlefield = game.battlefield;
    Battle & battle = *battlefield.battle;

    if (!battle.awaitingStart)
    {
        return std::unexpected{Rejection::Refused};
    }

    battle.awaitingStart = false;
    battle.activity.rest();
    game.events(battle_event::PhaseStarted{});

    if (!isHuman(battlefield, battlefield.currentPlayer))
    {
        return {};
    }

    battlefield.viewer = battlefield.currentPlayer;
    restoreOccupancy(battlefield);
    const int first = eligibleUnit(battlefield, -1, game.playMode != 0);
    battle.noSelection = first < 0;

    if (first >= 0)
    {
        battle.bank = weapon_bank::selection(select(battlefield, first).shotsRemaining);
        aimSelected(game);
    }

    return {};
}

Result carryOut(BattleGame & game, const battle_order::ShowRange & order)
{
    if ((order.mode < 0) || (order.mode >= battle_order::ShowRange::modes))
    {
        return std::unexpected{Rejection::Refused};
    }

    game.battlefield.battle->rangeOverlay = order.mode;
    game.events(battle_event::RangeRefreshed{.changed = updateRange(game.battlefield)});
    return {};
}

Result carryOut(BattleGame & game, const battle_order::SelectBank & order)
{
    if ((order.bank < 0) || (order.bank >= weapon_bank::banks))
    {
        return std::unexpected{Rejection::Refused};
    }

    game.battlefield.battle->bank = order.bank;
    return {};
}

Result carryOut(BattleGame & game, const battle_order::SetFormation & order)
{
    game.battlefield.moveInFormation = order.together;
    return {};
}

Result carryOut(BattleGame & game, const battle_order::SetSpeed & order)
{
    if ((order.speed < 1) || (order.speed > battle_order::SetSpeed::fastest))
    {
        return std::unexpected{Rejection::Refused};
    }

    game.battlefield.battle->speed = order.speed;
    return {};
}

Result carryOutForAi(BattleGame & game, const battle_order::Move & move)
{
    return require(aiMove(game, select(game.battlefield, move.unitIndex), move.goal.x, move.goal.y), Rejection::Refused);
}

Result carryOutForAi(BattleGame & game, const battle_order::Fire & fire)
{
    Battlefield & battlefield = game.battlefield;

    if ((fire.target < 0) || (fire.target >= battlefield.count))
    {
        return std::unexpected{Rejection::WrongUnit};
    }

    Unit & unit = select(battlefield, fire.unitIndex);
    battlefield.battle->bank = fire.bank;
    return require(fireBank(game, unit, battlefield.units.at(fire.target), fire.bank, false), Rejection::Refused);
}

Result carryOutForAi(BattleGame & game, const battle_order::MarkUnitDone & order)
{
    select(game.battlefield, order.unitIndex).flags |= unit_flag::done;
    return {};
}

Result carryOutForAi(BattleGame & game, const battle_order::Entrench & order)
{
    Unit & unit = select(game.battlefield, order.unitIndex);
    const bool infantry = unit.unitType->unitClass() == UnitClass::Infantry;

    if (!infantry || unit.entrenched || (unit.movementPoints < unit.unitType->halfMovementRate))
    {
        return std::unexpected{Rejection::Refused};
    }

    if (!canEntrench(game.battlefield.map, unit.position.x, unit.position.y))
    {
        return std::unexpected{Rejection::WrongGround};
    }

    unit.entrenching = true;
    positionSquadMembers(game, unit);
    unit.movementPoints = 0;
    game.battlefield.detachmentActivated = 1;
    return {};
}

Result carryOutForAi(BattleGame & game, const battle_order::CallAirStrike & /*order*/)
{
    Battle & battle = *game.battlefield.battle;
    const bool detachmentMode = game.playMode != 0;

    if (detachmentMode && battle.airStrikeUsed)
    {
        return std::unexpected{Rejection::AirStrikeUsed};
    }

    battle.airStrikeUnit = air_support::launchFlyer(game);
    battle.airStrikeUsed = detachmentMode && (battle.airStrikeUnit != nullptr);
    return require(battle.airStrikeUnit != nullptr, Rejection::NoFlyer);
}

Result carryOutForAi(BattleGame & game, const battle_order::RecallAirStrike & /*order*/)
{
    const bool flying = game.battlefield.battle->airStrikeUnit != nullptr;
    air_support::recall(game);
    return require(flying, Rejection::NoFlyer);
}

Result carryOutForAi(BattleGame & game, const battle_order::EndPhase & /*order*/)
{
    passPhase(game);
    return {};
}

template <class Order>
constexpr bool allowedInReview = requires { Order::allowedInReview; };

template <class Order>
constexpr bool allowedWhileBusy = requires { Order::allowedWhileBusy; };

Result validate(const Battlefield & battlefield, const BattleOrder & issuedOrder)
{
    if (!battlefield.battle)
    {
        return std::unexpected{Rejection::BattleOver};
    }

    return std::visit(
        [&]<class Order>(const Order & order) -> Result
        {
            if (!allowedInReview<Order> && (battlefield.review != 0))
            {
                return std::unexpected{Rejection::BattleOver};
            }

            // Game::searchStep can change the current player while the computer searches.
            const bool busy = isHuman(battlefield, battlefield.currentPlayer) && !battlefield.battle->activity.idle();

            if (!allowedWhileBusy<Order> && busy)
            {
                return std::unexpected{Rejection::Busy};
            }

            if constexpr (requires { order.unitIndex; })
            {
                return require(canOrder(battlefield, order.unitIndex), Rejection::WrongUnit);
            }

            return {};
        },
        issuedOrder);
}

} // namespace

std::expected<void, Rejection> submit(BattleGame & game, const BattleOrder & issuedOrder)
{
    const Battlefield & battlefield = game.battlefield;

    if (const Result valid = validate(battlefield, issuedOrder); !valid)
    {
        return valid;
    }

    const uint32_t step = battlefield.battle->step;
    const uint64_t before = game.orderLog != nullptr ? stateHash(battlefield, game.random) : 0;
    const uint32_t random = game.random.state;
    // The computer gives the same orders again during playback.
    const bool byPlayer =
        isHuman(battlefield, battlefield.currentPlayer) ||
        std::visit([]<class Order>(const Order & /*order*/) { return requires { Order::alwaysByPlayer; }; }, issuedOrder);

    const Result result = std::visit(
        [&](const auto & order) -> Result
        {
            if constexpr (requires { carryOutForAi(game, order); })
            {
                if (!isHuman(battlefield, battlefield.currentPlayer))
                {
                    return carryOutForAi(game, order);
                }
            }

            return carryOut(game, order);
        },
        issuedOrder);

    if (byPlayer && (game.orderLog != nullptr))
    {
        // A refused order can still change something, for example the unit's target.
        if (const uint64_t after = stateHash(battlefield, game.random); result || (after != before))
        {
            game.orderLog->push_back({.step = step, .random = random, .order = issuedOrder, .hash = after});
        }
    }

    return result;
}
