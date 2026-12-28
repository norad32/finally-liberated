#include "battle/board/occupancy.hpp"
#include "fl/battle/grid.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using test_support::CloseCombat;

TEST_CASE_METHOD(CloseCombat, "RouteBlocker_Should_IgnoreUnitWithoutTile", "[battle][occupancy]")
{
    session->units.at(1).unplaced = true;
    CHECK(routeBlocker(*session, session->units.front(), 4, 2) == nullptr);
}

TEST_CASE("RingTile_Should_ListAllTilesWithinTwoSteps", "[battle][occupancy]")
{
    const Position centre{.x = GENERATE(6, 7), .y = 6};

    for (int i = 0; i < 24; i++)
    {
        const auto tile = ringTile(centre, centre.x % 2, i);
        CHECK(staggeredDistance(centre.x, centre.y, tile.x, tile.y) == (i < 8 ? 1 : 2));
    }
}
