#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HopAgain_If_BarrageHasPayload", "[battle][weapons]")
{
    land(Missile::Barrage).payload = 2;
    resolve();
    CHECK(((battle->shot_count == 1) && (battle->shots.front().payload == 1)));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_EndBarrage_If_PayloadIsSpent", "[battle][weapons]")
{
    land(Missile::Barrage);
    resolve();
    CHECK(battle->shot_count == 0);
}
