#include "battle/movement/occupancy.hpp"
#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using test_support::Assault;

TEST_CASE_METHOD(Assault, "RouteBlocker_Should_IgnoreUnitWithoutTile", "[battle][occupancy]")
{
    session->units.at(1).unplaced = true;
    CHECK(routeBlocker(session.get(), &session->units.front(), 4, 2) == nullptr);
}

TEST_CASE("RingCell_Should_ListAllTilesWithinTwoSteps", "[battle][occupancy]")
{
    const Position center{.x = GENERATE(6, 7), .y = 6};

    for (int i = 0; i < 24; i++)
    {
        const auto tile = ringCell(center, center.x % 2, i);
        CHECK(staggeredDistance(center.x, center.y, tile.x, tile.y) == (i < 8 ? 1 : 2));
    }
}
