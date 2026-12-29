#include "battle/movement/route_progress.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/transport.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>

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

TEST_CASE_METHOD(Embarking, "TransferTick_Should_FinishEmbarking", "[battle][transport]")
{
    squad->squadMemberDelays.at(4) = 1;
    REQUIRE(embarkSquad(*squad));
    REQUIRE(squad->transferAction != 0);
    transferTick(*game, *squad, 1000);
    CHECK(squad->transferAction == 0);
    CHECK(squad->embarkedPose);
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

TEST_CASE_METHOD(Embarking, "Disembark_Should_FinishWithItsOwnMotion_If_AnotherUnitMoves", "[battle][transport]")
{
    timing->walk.fill({.steps = {{{.ms = 10}}}, .count = 1});
    squad->squadMemberDelays = {1, 1, 1, 1, 1};
    REQUIRE(embarkSquad(*squad));
    REQUIRE(disembark(*session, *transport));
    const SquadMember before = squad->squadMembers.front();
    battle->activity.move();
    advanceRoutes(*game, 10);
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

    for (int i = 0; (i < 1000) && (squad->transferAction != 0); i++)
    {
        transferTick(*game, *squad, 10);
    }

    CHECK(squad->transferAction == 0);
    CHECK(std::ranges::none_of(squad->squadMembers, &SquadMember::walking));
}
