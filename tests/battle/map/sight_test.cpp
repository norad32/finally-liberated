#include "battle/map/sight.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include <catch2/catch_test_macros.hpp>

namespace
{

// Three eastward steps, with the first intervening tile on a low ridge.
struct Ridge
{
    Map map{};

    Ridge()
    {
        map.width = 9;
        map.height = 8;
        map.tiles.allocate(72);
        REQUIRE(map.tiles);
        obstacle().flags = 0x10;
    }

    Tile & obstacle() { return map.tiles.at((4 * map.height) + map_limits::rowBias); }
};

} // namespace

TEST_CASE_METHOD(Ridge, "LineOfSight_Should_ClearRidge_If_ShotGrazesCrest", "[battle][sight]")
{
    CHECK(hasLineOfSight(map, 2, 0, 1, 8, 0, 1));
}

TEST_CASE_METHOD(Ridge, "LineOfSight_Should_BeBlocked_If_FeatureRaisesRidgeAboveShot", "[battle][sight]")
{
    obstacle().feature = 0x10;
    CHECK_FALSE(hasLineOfSight(map, 2, 0, 1, 8, 0, 1));
}

TEST_CASE_METHOD(Ridge, "LineOfSight_Should_AllowReciprocalShot_If_RisingShotClearsOnHeightTie", "[battle][sight]")
{
    map.tiles.at((6 * map.height) + map_limits::rowBias).feature = 0x30;
    REQUIRE(hasLineOfSight(map, 2, 0, 1, 8, 0, 4));
    CHECK(hasLineOfSight(map, 8, 0, 4, 2, 0, 1));
}

TEST_CASE_METHOD(Ridge, "LineOfSight_Should_IgnoreFeatureOnTargetTile", "[battle][sight]")
{
    obstacle().feature = 0xf0;
    CHECK(hasLineOfSight(map, 2, 0, 1, 4, 0, 1));
}

TEST_CASE_METHOD(Ridge, "TraceShotObstruction_Should_StopAtFirstDeflectorShieldAlongRay", "[battle][sight]")
{
    obstacle() = Tile{.feature = 8};
    map.tiles.at((6 * map.height) + map_limits::rowBias).feature = 8;
    const auto shieldTile = traceShotObstruction(map, {.x = 2, .y = 0}, {.x = 8, .y = 0}, true);
    CHECK((shieldTile && (shieldTile->column == 4)));
}

TEST_CASE_METHOD(Ridge, "TraceShotObstruction_Should_IgnoreDeflectorShieldBehindRidge", "[battle][sight]")
{
    map.tiles.at((6 * map.height) + map_limits::rowBias).feature = 8;
    CHECK_FALSE(traceShotObstruction(map, {.x = 2, .y = 0}, {.x = 8, .y = 0}, true));
}

TEST_CASE("SightHeight_Should_FollowAltitude", "[battle][sight]")
{
    CHECK(sightHeight(Unit{.altitude = 2 * board::elevationStep}) == 2);
}

TEST_CASE_METHOD(Ridge, "LineOfSight_Should_ClearHighRidge_If_TitansFaceEachOther", "[battle][sight]")
{
    obstacle().flags = 0x20;
    const int infantry = sightHeight(Unit{});
    const int titan = sightHeight(Unit{.flags = unit_flag::titan});
    CHECK_FALSE(hasLineOfSight(map, 2, 0, infantry, 8, 0, infantry));
    CHECK(hasLineOfSight(map, 2, 0, titan, 8, 0, titan));
}
