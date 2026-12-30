#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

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

TEST_CASE("PointDirection_Should_FaceNorth_If_OffsetIsOnePixelSideways", "[battle][grid]")
{
    CHECK(board::pointDirection(GENERATE(-1, 0, 1), 0) == 0);
}

TEST_CASE("PointDirection_Should_FollowFacingDial_If_OffsetPointsInEachDirection", "[battle][grid]")
{
    struct Example
    {
        int dx;
        int dy;
        int direction;
    };

    const auto example = GENERATE(Example{0, -100, 0},
                                  Example{200, -100, 1},
                                  Example{500, 0, 2},
                                  Example{200, 100, 3},
                                  Example{0, 100, 4},
                                  Example{-200, 100, 5},
                                  Example{-500, 0, 6},
                                  Example{-200, -100, 7});
    CHECK(board::pointDirection(example.dx, example.dy) == example.direction);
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

TEST_CASE("Adjacent_Should_StayInRow_If_MovingNorthEastFromEvenColumn", "[battle][grid]")
{
    const auto tile = board::adjacent({.x = 4, .y = 5, .facing = 3}, 1);
    CHECK(tile.x == 5);
    CHECK(tile.y == 5);
    CHECK(tile.facing == 3);
}

TEST_CASE("Adjacent_Should_ClimbOneRow_If_MovingNorthEastFromOddColumn", "[battle][grid]")
{
    const auto tile = board::adjacent({.x = 5, .y = 5}, 1);
    CHECK(tile.x == 6);
    CHECK(tile.y == 4);
}

TEST_CASE("Adjacent_Should_ReturnToStart_If_SteppingBack", "[battle][grid]")
{
    const int column = GENERATE(4, 5);
    const int direction = GENERATE(range(0, board::directions));
    const auto tile = board::adjacent(board::adjacent({.x = column, .y = 5}, direction), (direction + 4) % board::directions);
    CHECK(tile.x == column);
    CHECK(tile.y == 5);
}

TEST_CASE("SameTile_Should_IgnoreFacing", "[battle][grid]")
{
    CHECK(sameTile({.x = 3, .y = 4, .facing = 1}, {.x = 3, .y = 4, .facing = 6}));
    CHECK_FALSE(sameTile({.x = 3, .y = 4}, {.x = 4, .y = 3}));
}

TEST_CASE("PushRoute_Should_RejectTheFirstRouteBeyondCapacity", "[battle][grid]")
{
    RouteHeap routes{};
    for (int i = 0; i < map_limits::routeCapacity; ++i)
    {
        REQUIRE(pushRoute(&routes, {.priority = 1}));
    }
    CHECK_FALSE(pushRoute(&routes, {.priority = 0}));
}

TEST_CASE("PopRoute_Should_Fail_If_TheLastRouteHasAlreadyBeenTaken", "[battle][grid]")
{
    RouteHeap routes{};
    REQUIRE(pushRoute(&routes, {.priority = 1}));
    RouteNode next{};
    REQUIRE(popRoute(&routes, &next));
    CHECK_FALSE(popRoute(&routes, &next));
}

TEST_CASE("PointDirection_Should_KeepTheDiagonalAtTheHorizontalLimit", "[battle][grid]")
{
    struct Example
    {
        int x;
        int direction;
    };
    const auto example = GENERATE(Example{7, 1}, Example{8, 1}, Example{9, 1}, Example{10, 2});
    CAPTURE(example.x);
    CHECK(board::pointDirection(example.x, -2) == example.direction);
}

TEST_CASE("PointDirection_Should_KeepTheDiagonalAtTheVerticalLimit", "[battle][grid]")
{
    struct Example
    {
        int y;
        int direction;
    };
    const auto example = GENERATE(Example{3, 5}, Example{4, 5}, Example{5, 4});
    CAPTURE(example.y);
    CHECK(board::pointDirection(-4, example.y) == example.direction);
}
