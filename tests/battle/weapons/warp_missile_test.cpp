#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE_METHOD(test_support::Impact, "Fire_Should_LaunchWarpMissilesFromTheThirdWeaponSlotOnlyForTitans", "[battle][weapons]")
{
    struct Launch
    {
        bool firingTitan;
        int height;
        int endHeight;
    };
    const auto launch = GENERATE(Launch{false, 7, 31}, Launch{true, 19, 43});
    CAPTURE(launch.firingTitan);
    gun.flags = warp;
    type.offsets.front().at(2) = 7;
    type.offsets.at(2).at(2) = 19;
    if (launch.firingTitan)
    {
        shooter->flags |= unit_flag::titan;
        shooter->weaponSlots.front() = &gun;
        shooter->quantity.front() = 1;
    }
    shooter->position.facing = board::standing(4);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    const Flight & flight = battle->shots.front().flight;
    CHECK(flight.height == launch.height);
    CHECK(flight.endHeight == launch.endHeight);
}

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
