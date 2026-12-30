#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>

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

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_ClearRidge_If_ShotGrazesCrest", "[battle][sight]")
{
    CHECK(hasLineOfSight(map, 2, 0, 1, 8, 0, 1));
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_BeBlocked_If_FeatureRaisesRidgeAboveShot", "[battle][sight]")
{
    obstacle().feature = 0x10;
    CHECK_FALSE(hasLineOfSight(map, 2, 0, 1, 8, 0, 1));
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_AllowReciprocalShot_If_RisingShotClearsOnHeightTie", "[battle][sight]")
{
    map.tiles.at((6 * map.height) + map_limits::rowBias).feature = 0x30;
    REQUIRE(hasLineOfSight(map, 2, 0, 1, 8, 0, 4));
    CHECK(hasLineOfSight(map, 8, 0, 4, 2, 0, 1));
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_IgnoreFeatureOnTargetTile", "[battle][sight]")
{
    obstacle().feature = 0xf0;
    CHECK(hasLineOfSight(map, 2, 0, 1, 4, 0, 1));
}

TEST_CASE("SightHeight_Should_FollowAltitude", "[battle][sight]")
{
    CHECK(sightHeight(Unit{.altitude = 2 * board::elevationStep}) == 2);
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_ClearHighRidge_If_TitansFaceEachOther", "[battle][sight]")
{
    obstacle().flags = 0x20;
    const int infantry = sightHeight(Unit{});
    const int titan = sightHeight(Unit{.flags = unit_flag::titan});
    CHECK_FALSE(hasLineOfSight(map, 2, 0, infantry, 8, 0, infantry));
    CHECK(hasLineOfSight(map, 2, 0, titan, 8, 0, titan));
}

TEST_CASE("CreateSight_Should_RejectAnEmptyPlane", "[battle][sight]")
{
    CHECK_FALSE(createSight(0, 5));
    CHECK_FALSE(createSight(1, 4));
}

TEST_CASE("CreateSight_Should_AllowASingleColumnWithOneRowBeyondTheBias", "[battle][sight]")
{
    auto sight = createSight(1, 5);
    REQUIRE(sight);
    CHECK(sight.view().size() == 5);
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_RejectMissingEndpoints", "[battle][sight]")
{
    const int column = GENERATE(-1, 9);
    CAPTURE(column);
    CHECK_FALSE(hasLineOfSight(map, column, 0, 0, 4, 0, 0));
}

TEST_CASE_METHOD(Ridge, "HasLineOfSight_Should_AllowUnitsOnTheSameTile", "[battle][sight]")
{
    CHECK(hasLineOfSight(map, 4, 0, 0, 4, 0, 4));
}

namespace
{

struct Scouts
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();
    Unit * scout = &battlefield->units.front();
    Unit * enemy = &battlefield->units.at(1);

    Scouts()
    {
        auto & map = battlefield->map;
        map.width = 9;
        map.height = 12;
        map.tiles.allocate(108);
        REQUIRE(map.tiles);
        battlefield->count = 2;
        scout->position = {.x = 2, .y = 1};
        enemy->position = {.x = 6, .y = 1};
        enemy->armyIndex = 1;
    }
};

struct ShieldedRay : Scouts
{
    BattleGame game{.battlefield = *battlefield};
    Weapon gun{.range = 10, .penetration = 50, .rateOfFire = 1};
    UnitType tank{.flags = unit_type_flag::vehicle, .count = 1};
    UnitTiming timing{};

    ShieldedRay()
    {
        battlefield->battle = std::make_unique<Battle>();
        battlefield->battle->deflectorShields = true;
        tank.weapon.front() = &gun;
        tank.weaponsInSlot.front() = 1;
        tank.baseHitChance.front() = 100;
        scout->unitType = enemy->unitType = &tank;
        scout->timing = enemy->timing = &timing;
        scout->shotsRemaining = 1;
        scout->position.facing = board::standing(2);
        enemy->position.x = 8;
        game.random.counter = 0;
    }

    Tile & at(int column)
    {
        Tile * tile = mapTile(battlefield->map, column, 1);
        REQUIRE(tile);
        return *tile;
    }

    const Projectile & fire()
    {
        REQUIRE(submit(game, battle_order::Fire{.target = 1}));
        REQUIRE(battlefield->battle->shotCount == 1);
        return battlefield->battle->shots.front();
    }
};

} // namespace

TEST_CASE_METHOD(ShieldedRay, "Fire_Should_StopAtFirstDeflectorShieldAlongRay", "[battle][sight]")
{
    at(4).feature = 8;
    at(6).feature = 8;
    const auto & shot = fire();
    REQUIRE(shot.redirected);
    CHECK(sameTile(shot.tile, {.x = 4, .y = 1}));
}

TEST_CASE_METHOD(ShieldedRay, "Fire_Should_IgnoreDeflectorShieldBehindRidge", "[battle][sight]")
{
    scout->altitude = enemy->altitude = board::elevationStep;
    at(4).flags = 0x10;
    at(6).feature = 8;
    CHECK(fire().result == combat::ImpactResult::Penetrated);
}

TEST_CASE_METHOD(ShieldedRay, "Fire_Should_SkipShieldCoverageStartingAtTheMuzzle", "[battle][sight]")
{
    at(2).feature = at(4).feature = at(6).feature = 8;
    CHECK(fire().result == combat::ImpactResult::Penetrated);
}

TEST_CASE_METHOD(ShieldedRay, "Fire_Should_BypassAContinuousShieldReachingTheMapEdge", "[battle][sight]")
{
    at(2).feature = at(4).feature = at(6).feature = at(8).feature = 8;
    CHECK(fire().result == combat::ImpactResult::Penetrated);
}

TEST_CASE_METHOD(Scouts, "UpdateLinesOfSight_Should_RevealBothUnitsOnOpenGround", "[battle][sight]")
{
    updateLinesOfSight(*battlefield, *scout);
    CHECK(hasLineOfSight(0, *enemy));
    CHECK(hasLineOfSight(1, *scout));
}

TEST_CASE_METHOD(Scouts, "UpdateLinesOfSight_Should_IgnoreDestroyedScouts", "[battle][sight]")
{
    scout->flags = unit_flag::destroyed;
    updateLinesOfSight(*battlefield, *scout);
    CHECK_FALSE(hasLineOfSight(0, *enemy));
}

TEST_CASE_METHOD(Scouts, "UpdateLinesOfSight_Should_IgnoreInactiveEnemies", "[battle][sight]")
{
    enemy->flags = GENERATE(unit_flag::embarked, unit_flag::destroyed);
    CAPTURE(enemy->flags);
    updateLinesOfSight(*battlefield, *scout);
    CHECK_FALSE(hasLineOfSight(1, *scout));
}

TEST_CASE_METHOD(Scouts, "UpdateLinesOfSight_Should_HideTheScoutAfterMovingBehindARidge", "[battle][sight]")
{
    updateLinesOfSight(*battlefield, *scout);
    REQUIRE(hasLineOfSight(1, *scout));
    Tile * ridge = mapTile(battlefield->map, 2, 1);
    REQUIRE(ridge);
    ridge->feature = 0x40;
    scout->position.x = 0;
    updateLinesOfSight(*battlefield, *scout);
    CHECK_FALSE(hasLineOfSight(1, *scout));
}

TEST_CASE_METHOD(Scouts, "UpdateLinesOfSight_Should_LimitUndoToTheFirstSighting", "[battle][sight]")
{
    scout->undo = scout->undoPoint();
    scout->position.x = 4;
    updateLinesOfSight(*battlefield, *scout);
    REQUIRE(hasLineOfSight(0, *enemy));
    scout->position.x = 2;
    updateLinesOfSight(*battlefield, *scout);
    CHECK(scout->undo.position.x == 4);
}

TEST_CASE_METHOD(Scouts, "ClearLinesOfSight_Should_OnlyHideUnitsOfTheChosenArmy", "[battle][sight]")
{
    updateLinesOfSight(*battlefield, *scout);
    REQUIRE(hasLineOfSight(0, *enemy));
    REQUIRE(hasLineOfSight(1, *scout));
    clearLinesOfSight(*battlefield, 1U);
    CHECK_FALSE(hasLineOfSight(1, *scout));
    CHECK(hasLineOfSight(0, *scout));
    CHECK(hasLineOfSight(0, *enemy));
}
