#include "battle/movement/travel_cost.hpp"
#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::Patrol;

TEST_CASE_METHOD(Patrol, "CanLand_Should_RejectCrossing_If_DestinationDoesNotAllowEntryFromWest", "[battle][travel_cost]")
{
    crossing().crossings = 1U << 2U;
    CHECK_FALSE(canLand(session.get(), &session->units.front(), 4, 0, 2));
}
