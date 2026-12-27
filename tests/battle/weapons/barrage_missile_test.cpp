#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HopAgain_If_BarrageHasPayload", "[battle][weapons]")
{
    land(barrage).payload = 2;
    resolve();
    CHECK(((battle->shotCount == 1) && (battle->shots.front().payload == 1)));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_EndBarrage_If_PayloadIsSpent", "[battle][weapons]")
{
    land(barrage);
    resolve();
    CHECK(battle->shotCount == 0);
}
