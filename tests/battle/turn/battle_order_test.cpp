#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>

namespace
{

using battle_order::CallAirStrike;
using battle_order::Charge;
using battle_order::CycleUnit;
using battle_order::Disembark;
using battle_order::Embark;
using battle_order::EndPhase;
using battle_order::Entrench;
using battle_order::Face;
using battle_order::FinishDetachment;
using battle_order::Fire;
using battle_order::MarkUnitDone;
using battle_order::Move;
using battle_order::RecallAirStrike;
using battle_order::Select;

struct Orders : test_support::TwoUnits
{
    Orders()
    {
        constexpr size_t tiles = size_t{size} * size;
        session->search.routeCosts.allocate(tiles);
        session->search.influence.allocate(tiles);
        shooter->movementPoints = 8;
        type.halfMovementRate = 8;
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
    }

    [[nodiscard]] uint64_t hash() const { return stateHash(*session, game->random); }
    std::expected<void, Rejection> order(const BattleOrder & issuedOrder) { return submit(*game, issuedOrder); }
    [[nodiscard]] static std::expected<void, Rejection> rejected(Rejection reason) { return std::unexpected{reason}; }
};

} // namespace

TEST_CASE_METHOD(Orders, "Submit_Should_ChangeNothing_If_AnotherOrderIsUnderWay", "[battle][order]")
{
    const BattleOrder issuedOrder = GENERATE(BattleOrder{Move{.goal = {.x = 10, .y = 8}}},
                                             BattleOrder{Fire{.target = 1}},
                                             BattleOrder{Charge{.target = 1}},
                                             BattleOrder{Face{.facing = 3}},
                                             BattleOrder{MarkUnitDone{}},
                                             BattleOrder{CycleUnit{}},
                                             BattleOrder{EndPhase{}});
    shooter->undo.valid = true;
    battle->activity.move();
    const uint64_t before = hash();
    CHECK(order(issuedOrder) == rejected(Rejection::Busy));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Submit_Should_ChangeNothing_If_UnitCantTakeOrders", "[battle][order]")
{
    const int unitIndex = GENERATE(-1, 1, 2);
    const uint64_t before = hash();
    CHECK(order(MarkUnitDone{.unitIndex = unitIndex}) == rejected(Rejection::WrongUnit));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_UnitIsLost", "[battle][order]")
{
    shooter->detached = true;
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}) == rejected(Rejection::WrongUnit));
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_BattleIsBeingReviewed", "[battle][order]")
{
    session->review = 1;
    CHECK(order(MarkUnitDone{}) == rejected(Rejection::BattleOver));
    CHECK(order(CycleUnit{}));
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_ThereIsNoBattle", "[battle][order]")
{
    session->battle.reset();
    CHECK(order(EndPhase{}) == rejected(Rejection::BattleOver));
}

TEST_CASE_METHOD(Orders, "Move_Should_StartMoving", "[battle][order]")
{
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}));
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_TileIsOffTheMap", "[battle][order]")
{
    CHECK(order(Move{.goal = {.x = size, .y = 8}}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Move_Should_KeepFormation_If_Refused", "[battle][order]")
{
    CHECK_FALSE(order(Move{.goal = {.x = size, .y = 8}, .inFormation = true}));
    CHECK_FALSE(session->moveInFormation);
}

TEST_CASE_METHOD(Orders, "Fire_Should_HitUnit_If_EarlierShotAtTileWasInterrupted", "[battle][order]")
{
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    shooter->position.facing = board::standing(0);
    battle->locationOrder = true;
    battle->areaFocus = {.x = 2, .y = 2};
    REQUIRE(order(Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));

    for (int i = 0; (i < 500) && (battle->shotCount == 0); i++)
    {
        advanceBattle(*game);
    }

    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().target == 1);
}

TEST_CASE_METHOD(Orders, "Fire_Should_RotateSquadFirst_If_TargetIsBehindIt", "[battle][order]")
{
    shooter->flags |= unit_flag::squad;
    shooter->position.facing = board::standing(0);
    timing->idleCount.fill(1);
    CHECK(order(Fire{.bank = weapon_bank::primary, .target = 1}));
    CHECK(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Orders, "Fire_Should_UseTargetAndWeaponBankOfOrder", "[battle][order]")
{
    shooter->position.facing = board::standing(4);
    shooter->flags |= unit_flag::squad;
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    battle->bank = weapon_bank::tertiary;
    CHECK(order(Fire{.bank = weapon_bank::primary, .target = 1}));
    CHECK(shooter->target == 1);
    CHECK(battle->bank == weapon_bank::primary);
    CHECK(shooter->shotsRemaining == 0);
}

TEST_CASE_METHOD(Orders, "Fire_Should_BeRefused_If_UnitHasNoShotsLeft", "[battle][order]")
{
    shooter->shotsRemaining = 0;
    CHECK(order(Fire{.target = 1}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Hold_Should_FinishUnitAndKeepItsMoves", "[battle][order]")
{
    shooter->undo.valid = true;
    CHECK(order(MarkUnitDone{}));
    CHECK((shooter->flags & unit_flag::done) != 0U);
    CHECK_FALSE(shooter->undo.valid);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnUnitToItsOldTile", "[battle][order]")
{
    shooter->undo = {.position = {.x = 10, .y = 12}, .movementPoints = 8, .valid = true};
    CHECK(order(battle_order::Undo{}));
    CHECK(shooter->position.y == 12);
    CHECK(order(battle_order::Undo{}) == rejected(Rejection::NothingToUndo));
}

TEST_CASE_METHOD(Orders, "Undo_Should_BeRejected_If_AnotherUnitWasSelected", "[battle][order]")
{
    add(type, 0, {.x = 14, .y = 10});
    shooter->undo = {.position = {.x = 10, .y = 12}, .movementPoints = 8, .valid = true};
    CHECK(order(Select{.unitIndex = 2}));
    CHECK(order(Select{.unitIndex = 0}));
    CHECK(order(battle_order::Undo{}) == rejected(Rejection::NothingToUndo));
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_BeRejected_If_AnotherUnitGotAnOrder", "[battle][order]")
{
    add(type, 0, {.x = 14, .y = 10});
    shooter->undo = {.position = {.x = 10, .y = 12}, .movementPoints = 8, .valid = true};
    CHECK(order(Face{.unitIndex = 2, .facing = 1}));
    CHECK(order(battle_order::Undo{}) == rejected(Rejection::NothingToUndo));
}

TEST_CASE_METHOD(Orders, "Disembark_Should_BeRejected_If_TransportIsEmpty", "[battle][order]")
{
    CHECK(order(Disembark{}) == rejected(Rejection::NoPassengers));
}

TEST_CASE_METHOD(Orders, "Embark_Should_BeRejected_If_TransportIsHostile", "[battle][order]")
{
    CHECK(order(Embark{.transport = 1}) == rejected(Rejection::NoTransport));
}

TEST_CASE_METHOD(Orders, "Embark_Should_PreventUndo", "[battle][order]")
{
    const UnitType transportType{.flags = unit_type_flag::vehicle | unit_type_flag::transport, .transportCapacity = 1};
    add(transportType, 0, {.x = 12, .y = 10});
    shooter->flags |= unit_flag::squad;
    shooter->undo = {.position = {.x = 10, .y = 12}, .movementPoints = 8, .valid = true};
    REQUIRE(order(Embark{.transport = 2}));
    CHECK(order(battle_order::Undo{}) == rejected(Rejection::NothingToUndo));
    CHECK(shooter->transportId);
}

TEST_CASE_METHOD(Orders, "Face_Should_BeRefused_If_VehicleIsStillDriving", "[battle][order]")
{
    shooter->route.active = true;
    const uint64_t before = hash();
    CHECK(order(Face{.facing = 3}) == rejected(Rejection::Busy));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "SelectBank_Should_BeRefused_If_BankDoesNotExist", "[battle][order]")
{
    const int bank = GENERATE(-1, 4);
    CHECK(order(battle_order::SelectBank{.bank = bank}) == rejected(Rejection::Refused));
    CHECK(order(battle_order::SelectBank{.bank = weapon_bank::tertiary}));
    CHECK(battle->bank == weapon_bank::tertiary);
}

TEST_CASE_METHOD(Orders, "ShowRange_Should_BeRefused_If_ModeDoesNotExist", "[battle][order]")
{
    const int mode = GENERATE(-1, 3);
    CHECK(order(battle_order::ShowRange{.mode = mode}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Face_Should_BeRefused_If_FacingDoesNotExist", "[battle][order]")
{
    const int facing = GENERATE(-1, 8, 100);
    const uint64_t before = hash();
    CHECK(order(Face{.facing = facing}) == rejected(Rejection::Refused));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Fire_Should_BeRejected_If_TargetDoesNotExist", "[battle][order]")
{
    const int unitIndex = GENERATE(-2, 2);
    CHECK(order(Fire{.target = unitIndex}) == rejected(Rejection::WrongUnit));
}

TEST_CASE_METHOD(Orders, "CallAirStrike_Should_BeRejected_If_ThereIsNone", "[battle][order]")
{
    CHECK(order(CallAirStrike{}) == rejected(Rejection::NoFlyer));
    game->playMode = 1;
    battle->airStrikeUsed = true;
    CHECK(order(CallAirStrike{}) == rejected(Rejection::AirStrikeUsed));
}

TEST_CASE_METHOD(Orders, "RecallAirStrike_Should_SelectEarlierUnit", "[battle][order]")
{
    Unit & flyer = add(type, 0, {.x = 2, .y = 2});
    flyer.flags |= unit_flag::flyer;
    battle->airStrikeUnit = &flyer;
    battle->priorSelection = 0;
    session->selected = 2;
    CHECK(order(RecallAirStrike{}));
    CHECK(session->selected == 0);
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK((flyer.flags & unit_flag::destroyed) != 0U);
    CHECK(order(RecallAirStrike{}) == rejected(Rejection::NoFlyer));
}

TEST_CASE_METHOD(Orders, "EndPhase_Should_PassPhaseToNextArmy", "[battle][order]")
{
    CHECK(order(EndPhase{}));
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(Orders, "FinishDetachment_Should_MarkDetachmentDone", "[battle][order]")
{
    CHECK(order(FinishDetachment{.detachment = 1}));
    CHECK((session->armies.front().detachmentFlags.at(1) & detachment_flag::done) != 0U);
    CHECK(order(FinishDetachment{.detachment = -1}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Entrench_Should_CommitDetachment", "[battle][order]")
{
    timing->idleCount.fill(1);
    type.flags = unit_type_flag::infantry;
    REQUIRE(session->detachmentActivated == 0);
    REQUIRE(order(Entrench{}));
    CHECK(session->detachmentActivated == 1);
}

TEST_CASE_METHOD(Orders, "Unentrench_Should_LetSquadMove", "[battle][order]")
{
    timing->idleCount.fill(1);
    std::ranges::for_each(timing->entrenched, [](auto & steps) { steps.count = 1; });
    shooter->entrenched = true;
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}) == rejected(Rejection::Refused));
    CHECK(order(battle_order::Unentrench{}));
    CHECK(order(battle_order::Unentrench{}) == rejected(Rejection::Refused));
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}));
}

TEST_CASE_METHOD(Orders, "Entrench_Should_KeepShots_If_ComputerGivesTheOrder", "[battle][order]")
{
    session->armies.front().human = false;
    type.flags = unit_type_flag::infantry;
    CHECK(order(Entrench{}));
    CHECK(shooter->entrenching);
    CHECK(shooter->movementPoints == 0);
    CHECK(shooter->shotsRemaining == 1);
}

TEST_CASE_METHOD(Orders, "Fire_Should_NotRotateVehicle_If_ComputerGivesTheOrder", "[battle][order]")
{
    session->armies.front().human = false;
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    shooter->position.facing = board::standing(0);
    CHECK(order(Fire{.target = 1}));
    CHECK_FALSE(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK(shooter->shotsRemaining == 0);
}
