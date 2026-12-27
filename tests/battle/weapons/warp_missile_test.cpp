#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DestroyWholeSquad_If_WarpMissileHits", "[battle][weapons]")
{
    makeSquad();
    land(Missile::Warp);
    resolve();
    CHECK(members() == 0);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DamageTitanByPayload_If_WarpMissileHits", "[battle][weapons]")
{
    makeTitan();
    land(Missile::Warp).payload = 4;
    resolve();
    CHECK(target->damage == 4);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_IgnoreWreck_If_WarpMissileHits", "[battle][weapons]")
{
    target->flags |= unit_flag::destroyed;
    land(Missile::Warp);
    resolve();
    CHECK(battle->fallen_count == 0);
}
