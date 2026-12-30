#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DestroyWholeSquad_If_WarpMissileHits", "[battle][weapons]")
{
    makeSquad();
    land(warp).data = WarpShot{};
    resolve();
    CHECK(squadMembers() == 0);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DamageTitanByPayload_If_WarpMissileHits", "[battle][weapons]")
{
    makeTitan();
    land(warp).data = WarpShot{.damage = 4};
    resolve();
    CHECK(target->hitsTaken == 4);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_IgnoreWreck_If_WarpMissileHits", "[battle][weapons]")
{
    target->flags |= unit_flag::destroyed;
    land(warp).data = WarpShot{};
    resolve();
    CHECK(battle->lossCount == 0);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_SpareTheOccupantOfAnUntargetedWarpMissileTile",
                 "[battle][weapons]")
{
    Projectile & shot = land(warp);
    shot.target = -1;
    shot.data = WarpShot{.damage = 4};
    resolve();
    CHECK_FALSE(destroyed());
    CHECK(battle->shotCount == 0);
}
