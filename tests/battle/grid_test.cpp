#include "fl/battle/grid.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("TileDirection_Should_KeepFacing_If_TargetIsCurrentTile", "[battle][grid]")
{
    CHECK(tileDirection(7, 5, 7, 5, 6) == 6);
}

TEST_CASE("TileDirection_Should_FaceNorthEast_If_MovingRightFromEvenColumnOnSameRow", "[battle][grid]")
{
    CHECK(tileDirection(4, 5, 5, 5, 0) == 1);
}

TEST_CASE("TileDirection_Should_FaceSouthEast_If_MovingRightFromOddColumnOnSameRow", "[battle][grid]")
{
    CHECK(tileDirection(5, 5, 6, 5, 0) == 3);
}

TEST_CASE("StaggeredDistance_Should_CountOneStep_If_TargetIsLowerDiagonalNeighbour", "[battle][grid]")
{
    CHECK(staggeredDistance(4, 5, 5, 6) == 1);
}

TEST_CASE("PopRoute_Should_PreferGreaterTravelledCost_If_PrioritiesTie", "[battle][grid]")
{
    RouteHeap routes{};
    REQUIRE(pushRoute(&routes, {.priority = 7, .cost = 2, .estimate = 5, .x = 3, .y = 2}));
    REQUIRE(pushRoute(&routes, {.priority = 7, .cost = 5, .estimate = 2, .x = 6, .y = 2}));

    RouteNode next{};
    REQUIRE(popRoute(&routes, &next));
    CHECK(next.x == 6);
}
