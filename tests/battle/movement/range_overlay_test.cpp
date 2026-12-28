#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::Patrol;

TEST_CASE_METHOD(Patrol,
                 "WithinMovement_Should_AllowDestination_If_LastStepSpendsRemainingMovementPoints",
                 "[battle][range_overlay]")
{
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_RejectDirectRoute_If_OnePointShort", "[battle][range_overlay]")
{
    session->units.front().movementPoints = 3;
    CHECK_FALSE(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_UseRoadCost_If_RoadCrossesImpassableTerrain", "[battle][range_overlay]")
{
    session->units.front().movementPoints = 3;
    crossing() = Tile{.terrain = board::impassableToFoot, .road = true};
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeImpassableTerrain_If_NoRoadCrossesIt", "[battle][range_overlay]")
{
    crossing().terrain = board::impassableToFoot;
    CHECK_FALSE(withinMovement(*session, 4, 0));
}

TEST_CASE_METHOD(Patrol,
                 "WithinMovement_Should_ExcludeDestination_If_SealedCrossingForcesLongerRoute",
                 "[battle][range_overlay]")
{
    crossing().sealed = true;
    CHECK_FALSE(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_FindDetour_If_DirectCrossingIsSealed", "[battle][range_overlay]")
{
    crossing().sealed = true;
    session->units.front().movementPoints = 6;
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeOccupiedDestination", "[battle][range_overlay]")
{
    session->count = 2;
    auto & ally = session->units.at(1);
    ally.unitType = &infantry;
    ally.position = {.x = 4, .y = 0};
    CHECK_FALSE(withinMovement(*session, 4, 0));
}
