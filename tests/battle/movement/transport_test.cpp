#include "battle/movement/route_progress.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>

namespace
{

// A vehicle with room for one squad faces north. The squad stands behind it.
struct Boarding : test_support::Skirmish
{
    UnitType carrier{.flags = unit_type_flag::transport, .speed = 5, .category = 1};
    UnitType infantry{.flags = unit_type_flag::infantry};
    Unit * vehicle = &add(carrier, 0, {.x = 6, .y = 10});
    Unit * squad = &addSquad({.x = 6, .y = 11});

    Boarding() { vehicle->movement = 10; }

    Unit & addSquad(Position position)
    {
        Unit & unit = add(infantry, 0, position);
        unit.flags = unit_flag::squad;
        unit.movement = 4;
        return unit;
    }

    bool board(Unit & unit) { return embark(*session, unit, *vehicle).has_value(); }
};

} // namespace

TEST_CASE_METHOD(Boarding, "Embark_Should_SpendOneMovementPoint", "[battle][transport]")
{
    REQUIRE(board(*squad));
    CHECK(squad->movement == 3);
    CHECK(squad->transportId == vehicle->id);
}

TEST_CASE_METHOD(Boarding, "Embark_Should_RejectSquad_If_TransportIsFull", "[battle][transport]")
{
    REQUIRE(board(*squad));
    CHECK_FALSE(board(addSquad({.x = 6, .y = 9})));
}

TEST_CASE_METHOD(Boarding, "Embark_Should_RejectSquad_If_TransportIsTwoTilesAway", "[battle][transport]")
{
    squad->position.y = 12;
    CHECK_FALSE(board(*squad));
}

TEST_CASE_METHOD(Boarding, "Embark_Should_RejectSquad_If_MovementIsSpent", "[battle][transport]")
{
    squad->movement = 0;
    CHECK_FALSE(board(*squad));
}

TEST_CASE_METHOD(Boarding, "Embark_Should_RejectSquad_If_TransportBelongsToEnemy", "[battle][transport]")
{
    vehicle->armyIndex = 1;
    CHECK_FALSE(board(*squad));
}

TEST_CASE_METHOD(Boarding, "Embark_Should_RejectSquad_If_AircraftIsFlying", "[battle][transport]")
{
    vehicle->flags |= unit_flag::aircraft;
    vehicle->altitude = 2 * board::elevationStep;
    CHECK_FALSE(board(*squad));
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_PlaceSquadBehindTransport", "[battle][transport]")
{
    REQUIRE(board(*squad));
    vehicle->position = {.x = 6, .y = 5};
    REQUIRE(disembark(*session, *vehicle));
    CHECK_FALSE(squad->transportId.has_value());
    CHECK(squad->position.x == 6);
    CHECK(squad->position.y == 6);
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_LeaveSquadInTheOpen_If_ItBoardedFromCover", "[battle][transport]")
{
    squad->dugIn = true;
    REQUIRE(board(*squad));
    REQUIRE(disembark(*session, *vehicle));
    CHECK_FALSE(squad->dugIn);
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_ReduceMovement_If_TransportHasDriven", "[battle][transport]")
{
    squad->movement = 5;
    REQUIRE(board(*squad));
    vehicle->movement = 5;
    REQUIRE(disembark(*session, *vehicle));
    CHECK(squad->movement == 2);
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_KeepSquadAboard_If_ExitIsOccupied", "[battle][transport]")
{
    REQUIRE(board(*squad));
    addSquad({.x = 6, .y = 11});
    disembark(*session, *vehicle);
    CHECK(squad->transportId == vehicle->id);
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_ReleaseLastSquadFirst", "[battle][transport]")
{
    carrier.category = 2;
    Unit & second = addSquad({.x = 6, .y = 9});
    REQUIRE(board(*squad));
    REQUIRE(board(second));
    REQUIRE(disembark(*session, *vehicle));
    CHECK(squad->transportId.has_value());
    CHECK_FALSE(second.transportId.has_value());
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_DoNothing_If_TransportIsEmpty", "[battle][transport]")
{
    CHECK_FALSE(disembark(*session, *vehicle));
}

TEST_CASE_METHOD(Boarding, "TransferTick_Should_FinishBoarding", "[battle][transport]")
{
    squad->squadMemberDelays.at(4) = 1;
    REQUIRE(board(*squad));
    REQUIRE(squad->transferAction != 0);
    transferTick(*game, *squad, 1000);
    CHECK(squad->transferAction == 0);
    CHECK(squad->embarkedPose);
}

TEST_CASE_METHOD(Boarding, "RestorePassengers_Should_RebuildBoardingOrder", "[battle][transport]")
{
    carrier.category = 2;
    Unit & second = addSquad({.x = 6, .y = 9});
    squad->transportId = second.transportId = vehicle->id;
    REQUIRE(restorePassengers(*session));
    CHECK(second.passengerOrder == 1);
    CHECK(squad->passengerOrder == 2);
}

TEST_CASE_METHOD(Boarding, "RestorePassengers_Should_RejectSave_If_TransportIsOverloaded", "[battle][transport]")
{
    squad->transportId = addSquad({.x = 6, .y = 9}).transportId = vehicle->id;
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Boarding, "RestorePassengers_Should_RejectSave_If_TransportIsMissing", "[battle][transport]")
{
    squad->transportId = UnitId{999};
    CHECK_FALSE(restorePassengers(*session));
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_FinishWithItsOwnMotion_If_AnotherUnitMoves", "[battle][transport]")
{
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    squad->squadMemberDelays = {1, 1, 1, 1, 1};
    REQUIRE(board(*squad));
    REQUIRE(disembark(*session, *vehicle));
    const SquadMember before = squad->squadMembers.front();
    battle->activity.move();
    advanceRoutes(*game, 10);
    CHECK(squad->squadMembers.front().x == before.x);
    CHECK(squad->squadMembers.front().y == before.y);
    CHECK_FALSE(squad->arrived);
}

TEST_CASE_METHOD(Boarding, "Disembark_Should_StopEverySquadMember_If_SquadLeaderArrives", "[battle][transport]")
{
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    squad->squadMemberDelays = {1, 200, 1, 1, 1};
    REQUIRE(board(*squad));
    REQUIRE(disembark(*session, *vehicle));

    for (int i = 0; (i < 1000) && (squad->transferAction != 0); i++)
    {
        transferTick(*game, *squad, 10);
    }

    CHECK(squad->transferAction == 0);
    CHECK(std::ranges::none_of(squad->squadMembers, &SquadMember::walking));
}
