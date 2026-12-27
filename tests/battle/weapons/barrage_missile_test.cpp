#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HopAgain_If_BarrageHasPayload", "[battle][weapons]")
{
    land(barrage).data = BarrageShot{.hops = 2};
    resolve();
    REQUIRE(battle->shotCount == 1);
    CHECK(std::get<BarrageShot>(battle->shots.front().data).hops == 1);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_EndBarrage_If_PayloadIsSpent", "[battle][weapons]")
{
    land(barrage).data = BarrageShot{};
    resolve();
    CHECK(battle->shotCount == 0);
}
