#include "battle/board/occupancy.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::CloseCombat;

TEST_CASE_METHOD(CloseCombat, "RouteCost_Should_IgnoreTargetAlongWholeRoute_If_VehicleCharges", "[battle][route_search]")
{
    const int charge = approach();
    session->count = 1;
    CHECK(charge == approach());
}

TEST_CASE_METHOD(CloseCombat, "RouteCost_Should_LeaveTargetInPlace_If_ChargeWasPlanned", "[battle][route_search]")
{
    REQUIRE(approach() > 0);
    CHECK(routeBlocker(*session, session->units.front(), 4, 2) == &session->units.at(1));
}
