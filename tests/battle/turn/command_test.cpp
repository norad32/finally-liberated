#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/command.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>

namespace
{

using battle_command::CallAircraft;
using battle_command::Charge;
using battle_command::DigIn;
using battle_command::Disembark;
using battle_command::Embark;
using battle_command::EndPhase;
using battle_command::Face;
using battle_command::FinishDetachment;
using battle_command::Fire;
using battle_command::Hold;
using battle_command::Move;
using battle_command::RecallAircraft;
using battle_command::Select;
using battle_command::SelectNext;

struct Orders : test_support::Skirmish
{
    Orders()
    {
        constexpr size_t cells = size_t{size} * size;
        session->search.routeCosts.allocate(cells);
        session->search.influence.allocate(cells);
        shooter->movement = 8;
        type.speed = 8;
        session->armies.front().points = session->armies.at(1).points = 100;
    }

    [[nodiscard]] uint64_t hash() const { return stateHash(*session, game->rng); }
    std::expected<void, Rejection> order(const Command & command) { return submit(*game, command); }
    [[nodiscard]] static std::expected<void, Rejection> rejected(Rejection reason) { return std::unexpected{reason}; }
};

} // namespace

TEST_CASE_METHOD(Orders, "Submit_Should_ChangeNothing_If_AnotherOrderIsUnderWay", "[battle][command]")
{
    const Command command = GENERATE(Command{Move{.goal = {.x = 10, .y = 8}}},
                                     Command{Fire{.target = 1}},
                                     Command{Charge{.target = 1}},
                                     Command{Face{.heading = 3}},
                                     Command{Hold{}},
                                     Command{SelectNext{}},
                                     Command{EndPhase{}});
    shooter->undo.valid = true;
    battle->activity.move();
    const uint64_t before = hash();
    CHECK(order(command) == rejected(Rejection::Busy));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Submit_Should_ChangeNothing_If_UnitCantTakeOrders", "[battle][command]")
{
    const int unitIndex = GENERATE(-1, 1, 2);
    const uint64_t before = hash();
    CHECK(order(Hold{.unitIndex = unitIndex}) == rejected(Rejection::WrongUnit));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_UnitIsLost", "[battle][command]")
{
    shooter->detached = true;
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}) == rejected(Rejection::WrongUnit));
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_BattleIsBeingReviewed", "[battle][command]")
{
    session->review = 1;
    CHECK(order(Hold{}) == rejected(Rejection::BattleOver));
    CHECK(order(SelectNext{}));
}

TEST_CASE_METHOD(Orders, "Submit_Should_RejectOrder_If_ThereIsNoBattle", "[battle][command]")
{
    session->battle.reset();
    CHECK(order(EndPhase{}) == rejected(Rejection::BattleOver));
}

TEST_CASE_METHOD(Orders, "Move_Should_StartMoving", "[battle][command]")
{
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}));
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_TileIsOffTheMap", "[battle][command]")
{
    CHECK(order(Move{.goal = {.x = size, .y = 8}}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Move_Should_KeepFormation_If_Refused", "[battle][command]")
{
    CHECK_FALSE(order(Move{.goal = {.x = size, .y = 8}, .inFormation = true}));
    CHECK_FALSE(session->moveInFormation);
}

TEST_CASE_METHOD(Orders, "Fire_Should_HitUnit_If_EarlierShotAtTileWasInterrupted", "[battle][command]")
{
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    shooter->position.facing = board::standing(0);
    battle->cellOrder = true;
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

TEST_CASE_METHOD(Orders, "Fire_Should_RotateSquadFirst_If_TargetIsBehindIt", "[battle][command]")
{
    shooter->flags |= unit_flag::squad;
    shooter->position.facing = board::standing(0);
    timing->idleCount.fill(1);
    CHECK(order(Fire{.bank = 0, .target = 1}));
    CHECK(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK(battle->shotCount == 0);
    CHECK(shooter->uses == 1);
}

TEST_CASE_METHOD(Orders, "Fire_Should_UseTargetAndBankOfCommand", "[battle][command]")
{
    shooter->position.facing = board::standing(4);
    shooter->flags |= unit_flag::squad;
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    battle->bank = 3;
    CHECK(order(Fire{.bank = 0, .target = 1}));
    CHECK(shooter->target == 1);
    CHECK(battle->bank == 0);
    CHECK(shooter->uses == 0);
}

TEST_CASE_METHOD(Orders, "Fire_Should_BeRefused_If_UnitHasNoShotsLeft", "[battle][command]")
{
    shooter->uses = 0;
    CHECK(order(Fire{.target = 1}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Hold_Should_FinishUnitAndKeepItsMoves", "[battle][command]")
{
    shooter->undo.valid = true;
    CHECK(order(Hold{}));
    CHECK((shooter->flags & unit_flag::noOrders) != 0U);
    CHECK_FALSE(shooter->undo.valid);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnUnitToItsOldTile", "[battle][command]")
{
    shooter->undo = {.position = {.x = 10, .y = 12}, .movement = 8, .valid = true};
    CHECK(order(battle_command::Undo{}));
    CHECK(shooter->position.y == 12);
    CHECK(order(battle_command::Undo{}) == rejected(Rejection::NothingToUndo));
}

TEST_CASE_METHOD(Orders, "Undo_Should_BeRejected_If_AnotherUnitWasSelected", "[battle][command]")
{
    add(type, 0, {.x = 14, .y = 10});
    shooter->undo = {.position = {.x = 10, .y = 12}, .movement = 8, .valid = true};
    CHECK(order(Select{.unitIndex = 2}));
    CHECK(order(Select{.unitIndex = 0}));
    CHECK(order(battle_command::Undo{}) == rejected(Rejection::NothingToUndo));
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_BeRejected_If_AnotherUnitGotAnOrder", "[battle][command]")
{
    add(type, 0, {.x = 14, .y = 10});
    shooter->undo = {.position = {.x = 10, .y = 12}, .movement = 8, .valid = true};
    CHECK(order(Face{.unitIndex = 2, .heading = 1}));
    CHECK(order(battle_command::Undo{}) == rejected(Rejection::NothingToUndo));
}

TEST_CASE_METHOD(Orders, "Disembark_Should_BeRejected_If_TransportIsEmpty", "[battle][command]")
{
    CHECK(order(Disembark{}) == rejected(Rejection::NoPassengers));
}

TEST_CASE_METHOD(Orders, "Embark_Should_BeRejected_If_TransportIsHostile", "[battle][command]")
{
    CHECK(order(Embark{.transport = 1}) == rejected(Rejection::NoTransport));
}

TEST_CASE_METHOD(Orders, "Embark_Should_PreventUndo", "[battle][command]")
{
    const UnitType carrier{.flags = unit_type_flag::vehicle | unit_type_flag::transport, .category = 1};
    add(carrier, 0, {.x = 12, .y = 10});
    shooter->flags |= unit_flag::squad;
    shooter->undo = {.position = {.x = 10, .y = 12}, .movement = 8, .valid = true};
    REQUIRE(order(Embark{.transport = 2}));
    CHECK(order(battle_command::Undo{}) == rejected(Rejection::NothingToUndo));
    CHECK(shooter->transportId);
}

TEST_CASE_METHOD(Orders, "Face_Should_BeRefused_If_VehicleIsStillDriving", "[battle][command]")
{
    shooter->route.active = true;
    const uint64_t before = hash();
    CHECK(order(Face{.heading = 3}) == rejected(Rejection::Busy));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "SelectBank_Should_BeRefused_If_BankDoesNotExist", "[battle][command]")
{
    const int bank = GENERATE(-1, 4);
    CHECK(order(battle_command::SelectBank{.bank = bank}) == rejected(Rejection::Refused));
    CHECK(order(battle_command::SelectBank{.bank = 3}));
    CHECK(battle->bank == 3);
}

TEST_CASE_METHOD(Orders, "ShowRange_Should_BeRefused_If_ModeDoesNotExist", "[battle][command]")
{
    const int mode = GENERATE(-1, 3);
    CHECK(order(battle_command::ShowRange{.mode = mode}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "Face_Should_BeRefused_If_HeadingDoesNotExist", "[battle][command]")
{
    const int heading = GENERATE(-1, 8, 100);
    const uint64_t before = hash();
    CHECK(order(Face{.heading = heading}) == rejected(Rejection::Refused));
    CHECK(hash() == before);
}

TEST_CASE_METHOD(Orders, "Fire_Should_BeRejected_If_TargetDoesNotExist", "[battle][command]")
{
    const int unitIndex = GENERATE(-2, 2);
    CHECK(order(Fire{.target = unitIndex}) == rejected(Rejection::WrongUnit));
}

TEST_CASE_METHOD(Orders, "CallAircraft_Should_BeRejected_If_ThereIsNone", "[battle][command]")
{
    CHECK(order(CallAircraft{}) == rejected(Rejection::NoAircraft));
    game->playMode = 1;
    battle->strikeUsed = true;
    CHECK(order(CallAircraft{}) == rejected(Rejection::StrikeUsed));
}

TEST_CASE_METHOD(Orders, "RecallAircraft_Should_SelectEarlierUnit", "[battle][command]")
{
    Unit & aircraft = add(type, 0, {.x = 2, .y = 2});
    aircraft.flags |= unit_flag::aircraft;
    battle->sortie = &aircraft;
    battle->priorSelection = 0;
    session->selected = 2;
    CHECK(order(RecallAircraft{}));
    CHECK(session->selected == 0);
    CHECK(battle->sortie == nullptr);
    CHECK((aircraft.flags & unit_flag::destroyed) != 0U);
    CHECK(order(RecallAircraft{}) == rejected(Rejection::NoAircraft));
}

TEST_CASE_METHOD(Orders, "EndPhase_Should_PassPhaseToNextArmy", "[battle][command]")
{
    CHECK(order(EndPhase{}));
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(Orders, "FinishDetachment_Should_MarkDetachmentAsSpent", "[battle][command]")
{
    CHECK(order(FinishDetachment{.detachment = 1}));
    CHECK((session->armies.front().detachmentFlags.at(1) & detachment_flag::spent) != 0U);
    CHECK(order(FinishDetachment{.detachment = -1}) == rejected(Rejection::Refused));
}

TEST_CASE_METHOD(Orders, "DigIn_Should_CommitDetachment", "[battle][command]")
{
    timing->idleCount.fill(1);
    type.flags = unit_type_flag::infantry;
    REQUIRE(session->detachmentActivated == 0);
    REQUIRE(order(DigIn{}));
    CHECK(session->detachmentActivated == 1);
}

TEST_CASE_METHOD(Orders, "LeaveCover_Should_LetSquadMove", "[battle][command]")
{
    timing->idleCount.fill(1);
    std::ranges::for_each(timing->dugIn, [](auto & steps) { steps.count = 1; });
    shooter->dugIn = true;
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}) == rejected(Rejection::Refused));
    CHECK(order(battle_command::LeaveCover{}));
    CHECK(order(battle_command::LeaveCover{}) == rejected(Rejection::Refused));
    CHECK(order(Move{.goal = {.x = 10, .y = 8}}));
}

TEST_CASE_METHOD(Orders, "DigIn_Should_KeepShots_If_ComputerGivesTheOrder", "[battle][command]")
{
    session->armies.front().human = false;
    type.flags = unit_type_flag::infantry;
    CHECK(order(DigIn{}));
    CHECK(shooter->digging);
    CHECK(shooter->movement == 0);
    CHECK(shooter->uses == 1);
}

TEST_CASE_METHOD(Orders, "Fire_Should_NotRotateVehicle_If_ComputerGivesTheOrder", "[battle][command]")
{
    session->armies.front().human = false;
    type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
    shooter->position.facing = board::standing(0);
    CHECK(order(Fire{.target = 1}));
    CHECK_FALSE(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK(shooter->uses == 0);
}
