#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <expected>

namespace
{

// A transport with room for one squad faces north. The squad stands behind it.
struct Embarking : test_support::TwoUnits
{
    UnitType transportType{.flags = unit_type_flag::transport, .halfMovementRate = 5, .transportCapacity = 1};
    UnitType infantry{.flags = unit_type_flag::infantry};
    Unit * transport = &add(transportType, 0, {.x = 6, .y = 10});
    Unit * squad = &addSquad({.x = 6, .y = 11});

    Embarking() { transport->movementPoints = 10; }

    Unit & addSquad(Position position)
    {
        Unit & unit = add(infantry, 0, position);
        unit.flags = unit_flag::squad;
        unit.movementPoints = 4;
        return unit;
    }

    bool embarkSquad(Unit & unit) { return embark(*session, unit, *transport).has_value(); }
};

} // namespace

TEST_CASE_METHOD(Embarking, "Embark_Should_SpendOneMovementPoint", "[battle][transport]")
{
    REQUIRE(embarkSquad(*squad));
    CHECK(squad->movementPoints == 3);
    CHECK(squad->transportId == transport->id);
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectSquad_If_TransportIsFull", "[battle][transport]")
{
    REQUIRE(embarkSquad(*squad));
    CHECK_FALSE(embarkSquad(addSquad({.x = 6, .y = 9})));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectSquad_If_TransportIsTwoTilesAway", "[battle][transport]")
{
    squad->position.y = 12;
    CHECK_FALSE(embarkSquad(*squad));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectSquad_If_MovementPointsAreSpent", "[battle][transport]")
{
    squad->movementPoints = 0;
    CHECK_FALSE(embarkSquad(*squad));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectSquad_If_TransportBelongsToEnemy", "[battle][transport]")
{
    transport->armyIndex = 1;
    CHECK_FALSE(embarkSquad(*squad));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectSquad_If_FlyerIsFlying", "[battle][transport]")
{
    transport->flags |= unit_flag::flyer;
    transport->altitude = 2 * board::elevationStep;
    CHECK_FALSE(embarkSquad(*squad));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_MeasureHeightFromTheFlightFloor", "[battle][transport]")
{
    const int height = GENERATE(15, 16, 17, 31, 32, 33);
    CAPTURE(height);
    transport->flags |= unit_flag::flyer;
    transport->flightFloor = 48;
    transport->altitude = 48 + height;
    CHECK(embarkSquad(*squad) == (height < 32));
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectInactivePassengersAndTransports", "[battle][transport]")
{
    const auto flag = GENERATE(unit_flag::destroyed, unit_flag::embarked);
    const bool passenger = GENERATE(false, true);
    CAPTURE(passenger, flag);
    (passenger ? squad : transport)->flags |= flag;
    CHECK(embark(*session, *squad, *transport) == std::unexpected{Rejection::NoTransport});
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RequireATransportEvenWithSpareCapacity", "[battle][transport]")
{
    transportType.flags = unit_type_flag::vehicle;
    CHECK(embark(*session, *squad, *transport) == std::unexpected{Rejection::NoTransport});
}

TEST_CASE_METHOD(Embarking, "Embark_Should_RejectIndividualVehicles", "[battle][transport]")
{
    type.flags = unit_type_flag::vehicle;
    shooter->position = squad->position;
    shooter->movementPoints = 1;
    CHECK(embark(*session, *shooter, *transport) == std::unexpected{Rejection::NoTransport});
}

TEST_CASE_METHOD(Embarking, "Embark_Should_KeepMovementDuringDeployment", "[battle][transport]")
{
    session->battle.reset();
    REQUIRE(embarkSquad(*squad));
    CHECK(squad->movementPoints == 4);
    CHECK(squad->transferAction == 0);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_HoldTheSquadDuringDeployment", "[battle][transport]")
{
    session->battle.reset();
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    REQUIRE_FALSE(squad->transportId);
    CHECK((squad->flags & unit_flag::done) != 0U);
    CHECK(squad->transferAction == 0);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_PlaceSquadBehindTransport", "[battle][transport]")
{
    REQUIRE(embarkSquad(*squad));
    transport->position = {.x = 6, .y = 5};
    REQUIRE(disembark(*session, *transport));
    CHECK_FALSE(squad->transportId.has_value());
    CHECK(squad->position.x == 6);
    CHECK(squad->position.y == 6);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_LeaveSquadUnentrenched_If_ItEmbarkedWhileEntrenched", "[battle][transport]")
{
    squad->entrenched = true;
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    CHECK_FALSE(squad->entrenched);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_ReduceMovementPoints_If_TransportHasDriven", "[battle][transport]")
{
    squad->movementPoints = 5;
    REQUIRE(embarkSquad(*squad));
    transport->movementPoints = 5;
    REQUIRE(disembark(*session, *transport));
    CHECK(squad->movementPoints == 2);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_KeepSquadEmbarked_If_ExitIsOccupied", "[battle][transport]")
{
    REQUIRE(embarkSquad(*squad));
    addSquad({.x = 6, .y = 11});
    disembark(*session, *transport);
    CHECK(squad->transportId == transport->id);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_ReleaseLastSquadFirst", "[battle][transport]")
{
    transportType.transportCapacity = 2;
    Unit & second = addSquad({.x = 6, .y = 9});
    REQUIRE(embarkSquad(*squad));
    REQUIRE(embarkSquad(second));
    REQUIRE(disembark(*session, *transport));
    CHECK(squad->transportId.has_value());
    CHECK_FALSE(second.transportId.has_value());
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_DoNothing_If_TransportIsEmpty", "[battle][transport]")
{
    CHECK_FALSE(disembark(*session, *transport));
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_UseAbsoluteHeightEvenAboveRaisedGround", "[battle][transport]")
{
    const int altitude = GENERATE(31, 32, 33);
    CAPTURE(altitude);
    transport->flags |= unit_flag::flyer;
    REQUIRE(embarkSquad(*squad));
    transport->flightFloor = 16;
    transport->altitude = altitude;
    CHECK(disembark(*session, *transport) == (altitude < 32));
    CHECK(squad->transportId.has_value() == (altitude >= 32));
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_KeepPassengersAboardAtTheFirstColumnOrRow", "[battle][transport]")
{
    const bool west = GENERATE(false, true);
    const int edge = GENERATE(0, 1);
    CAPTURE(west, edge);
    REQUIRE(embarkSquad(*squad));
    transport->position = west ? Position{.x = edge + 2, .y = 10, .facing = board::standing(2)}
                               : Position{.x = 6, .y = edge + 1, .facing = board::standing(4)};
    REQUIRE(disembark(*session, *transport));
    CHECK(squad->transportId.has_value() == (edge == 0));
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_AllowTheLastTileButNotAnExitBeyondTheMap", "[battle][transport]")
{
    const bool east = GENERATE(false, true);
    const int beyond = GENERATE(0, 1);
    CAPTURE(east, beyond);
    REQUIRE(embarkSquad(*squad));
    const int column = session->map.width - 1 + beyond;
    const int row = session->map.height - map_limits::rowBias - 1 + beyond;
    transport->position = east ? Position{.x = column - 2, .y = 10, .facing = board::standing(board::west)}
                               : Position{.x = 6, .y = row - 1, .facing = board::standing(0)};
    REQUIRE(disembark(*session, *transport));
    CHECK(squad->transportId.has_value() == (beyond != 0));
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_RoundTheTransportPercentageBeforeScalingMovement", "[battle][transport]")
{
    transport->movementPoints = 3;
    REQUIRE(embarkSquad(*squad));
    transport->movementPoints = 2;
    REQUIRE(disembark(*session, *transport));
    REQUIRE_FALSE(squad->transportId);
    CHECK(squad->movementPoints == 1);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_LeaveNoMovementPoints_If_TheTransportHadNoneOnEmbarkation", "[battle][transport]")
{
    transport->movementPoints = 0;
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    REQUIRE_FALSE(squad->transportId);
    CHECK(squad->movementPoints == 0);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_DropOtherWeaponBanksOnly_If_PrimaryShotsExceedOne", "[battle][transport]")
{
    const int shots = GENERATE(0x10, 0x11, 0x12, 0x1f);
    CAPTURE(shots);
    squad->shotsRemaining = shots;
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    REQUIRE_FALSE(squad->transportId);
    CHECK(squad->shotsRemaining == (shots <= 0x11 ? shots : 1));
}

TEST_CASE_METHOD(Embarking,
                 "StepBattle_Should_MoveEmbarkingSquadMembersFivePixelsFromTheirLastDisplayedPosition",
                 "[battle][transport]")
{
    const int from = GENERATE(162, 222);
    CAPTURE(from);
    squad->position = {.x = from < 192 ? 4 : 8, .y = 10};
    squad->arrived = true;
    squad->squadMembers.back() = {.x = from, .y = 336};
    squad->squadMemberDelays.fill(1);
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    REQUIRE(embarkSquad(*squad));
    StepView view;
    REQUIRE(stepBattle(*game, 1, view));
    CHECK(squad->squadMembers.front().x == (from == 162 ? 167 : 217));
    CHECK(squad->squadMembers.front().y == 336);
}

TEST_CASE_METHOD(Embarking, "TransferTick_Should_FinishEmbarking", "[battle][transport]")
{
    squad->squadMemberDelays.at(4) = 1;
    REQUIRE(embarkSquad(*squad));
    REQUIRE(squad->transferAction != 0);
    transferTick(*game, *squad, 1000);
    CHECK(squad->transferAction == 0);
    CHECK(squad->embarkedPose);
}

TEST_CASE_METHOD(Embarking, "TransferTick_Should_KeepAnEarlyArrivalStillUntilTheSquadLeaderEmbarks", "[battle][transport]")
{
    squad->squadMemberDelays.front() = 1;
    squad->squadMemberDelays.back() = 100;
    REQUIRE(embarkSquad(*squad));
    transferTick(*game, *squad, 50);
    const auto & first = squad->squadMembers.front();
    REQUIRE_FALSE(first.walking);
    REQUIRE(squad->squadMembers.back().walking);
    const int y = first.y;
    transferTick(*game, *squad, 50);
    CHECK(first.y == y);
    CHECK_FALSE(squad->embarkedPose);
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RebuildEmbarkingOrder", "[battle][transport]")
{
    transportType.transportCapacity = 2;
    Unit & second = addSquad({.x = 6, .y = 9});
    squad->transportId = second.transportId = transport->id;
    REQUIRE(restorePassengers(*session));
    CHECK(second.passengerOrder == 1);
    CHECK(squad->passengerOrder == 2);
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectSave_If_TransportIsOverloaded", "[battle][transport]")
{
    squad->transportId = addSquad({.x = 6, .y = 9}).transportId = transport->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectSave_If_TransportIsMissing", "[battle][transport]")
{
    squad->transportId = UnitId{999};
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_OnlyAcceptMovementWithinTheTransportAllowance", "[battle][transport]")
{
    const int movement = GENERATE(-1, 0, 1, 9, 10, 11);
    CAPTURE(movement);
    squad->transportId = transport->id;
    squad->initialTransportMovementPoints = static_cast<int16_t>(movement);
    CHECK(restorePassengers(*session) == ((movement >= 0) && (movement <= 10)));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectASelfReference", "[battle][transport]")
{
    transport->transportId = transport->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectAnEnemyTransport", "[battle][transport]")
{
    transport->armyIndex = 1;
    squad->transportId = transport->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectANonTransport", "[battle][transport]")
{
    transportType.flags = unit_type_flag::vehicle;
    squad->transportId = transport->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "RestorePassengers_Should_RejectNestedTransports", "[battle][transport]")
{
    transport->transportId = add(transportType, 0, {.x = 8, .y = 10}).id;
    squad->transportId = transport->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_UnloadTheFirstSavedPassengerFirst", "[battle][transport]")
{
    transportType.transportCapacity = 2;
    Unit & second = addSquad({.x = 6, .y = 9});
    squad->transportId = second.transportId = transport->id;
    squad->flags |= unit_flag::embarked;
    second.flags |= unit_flag::embarked;
    REQUIRE(restorePassengers(*session));
    REQUIRE(disembark(*session, *transport));
    CHECK_FALSE(squad->transportId);
    CHECK(second.transportId == transport->id);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_FinishWithItsOwnMotion_If_AnotherUnitMoves", "[battle][transport]")
{
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    squad->squadMemberDelays = {1, 1, 1, 1, 1};
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    squad->squadMembers.front().delay = 11;
    const SquadMember before = squad->squadMembers.front();
    battle->activity.move();
    StepView view;
    REQUIRE(stepBattle(*game, 10, view));
    CHECK(squad->squadMembers.front().x == before.x);
    CHECK(squad->squadMembers.front().y == before.y);
    CHECK_FALSE(squad->arrived);
}

TEST_CASE_METHOD(Embarking, "Disembark_Should_StopEverySquadMember_If_SquadLeaderArrives", "[battle][transport]")
{
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    squad->squadMemberDelays = {1, 200, 1, 1, 1};
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));

    StepView view;
    for (int i = 0; (i < 1000) && (squad->transferAction != 0); i++)
    {
        REQUIRE(stepBattle(*game, 10, view));
    }

    CHECK(squad->transferAction == 0);
    CHECK(std::ranges::none_of(squad->squadMembers, &SquadMember::walking));
}
