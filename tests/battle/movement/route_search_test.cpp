#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::Assault;
using test_support::Patrol;

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_AllowDestination_If_LastStepSpendsRemainingPoints", "[battle][route_search]")
{
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_RejectDirectRoute_If_OnePointShort", "[battle][route_search]")
{
    session->units.front().movement = 3;
    CHECK_FALSE(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_UseRoadCost_If_RoadCrossesImpassableTerrain", "[battle][route_search]")
{
    session->units.front().movement = 3;
    crossing() = Cell{.terrain = 4, .road = true};
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeImpassableTerrain_If_NoRoadCrossesIt", "[battle][route_search]")
{
    crossing().terrain = 4;
    CHECK_FALSE(withinMovement(session.get(), 4, 0));
}

TEST_CASE_METHOD(Patrol,
                 "WithinMovement_Should_ExcludeDestination_If_SealedCrossingForcesLongerRoute",
                 "[battle][route_search]")
{
    crossing().sealed = true;
    CHECK_FALSE(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_FindDetour_If_DirectCrossingIsSealed", "[battle][route_search]")
{
    crossing().sealed = true;
    session->units.front().movement = 6;
    CHECK(withinMovement(session.get(), 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeOccupiedDestination", "[battle][route_search]")
{
    session->count = 2;
    auto & ally = session->units.at(1);
    ally.unitType = &infantry;
    ally.position = {.x = 4, .y = 0};
    CHECK_FALSE(withinMovement(session.get(), 4, 0));
}

TEST_CASE_METHOD(Assault, "RouteCost_Should_IgnoreTargetAlongWholePath_If_VehicleCharges", "[battle][route_search]")
{
    const int charge = approach();
    session->count = 1;
    CHECK(charge == approach());
}

TEST_CASE_METHOD(Assault, "RouteCost_Should_LeaveTargetInPlace_If_ChargeWasPlanned", "[battle][route_search]")
{
    REQUIRE(approach() > 0);
    CHECK(routeBlocker(session.get(), &session->units.front(), 4, 2) == &session->units.at(1));
}
