#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/timing.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <variant>

using test_support::TwoUnits;

TEST_CASE_METHOD(TwoUnits, "Fire_Should_StopAMissAtTheTarget_If_TheWeaponHasAMinimumRange", "[battle][weapons]")
{
    const bool minimumRange = GENERATE(false, true);
    CAPTURE(minimumRange);
    gun.range = 16;
    gun.flags = minimumRange ? weapon_flag::minimumRange : 0U;
    type.baseHitChance.front() = 0;
    shooter->position.facing = board::standing(4);
    game->random.counter = 1;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    const auto & shot = battle->shots.front();
    REQUIRE(shot.result == combat::ImpactResult::None);
    const Pixel aim = combat::tilePoint(session->map, target->position);
    CHECK((shot.flight.y + shot.flight.dy == aim.y) == minimumRange);
}

TEST_CASE_METHOD(TwoUnits, "Fire_Should_FindTheLastMissileSheetInAFullSet", "[battle][weapons]")
{
    const bool present = GENERATE(false, true);
    CAPTURE(present);
    gun.primary = 100;
    shooter->position.facing = board::standing(4);
    for (int i = 0; i < missile_art::missileSheets; i++)
    {
        battle->timing.missiles.at(i).key = i + 1;
    }
    if (present)
    {
        battle->timing.missiles.back().key = gun.primary;
    }
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().flight.sheet == (present ? 31 : -1));
}

TEST_CASE_METHOD(TwoUnits, "Fire_Should_FireOrdinaryShot_If_EffectIsMissing", "[battle][weapons]")
{
    gun.flags = weapon_flag::specialClass | 5U;
    shooter->position.facing = board::standing(4);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    const Projectile & shot = battle->shots.front();
    CHECK(shot.area == 0);
    CHECK(shot.flight.travelStep == Flight::shotStep);
    CHECK(std::holds_alternative<std::monostate>(shot.data));
}

TEST_CASE_METHOD(TwoUnits, "FireAtLocation_Should_FollowTheScatteredTileBehindARidge", "[battle][weapons]")
{
    struct Scatter
    {
        uint32_t counter;
        int column;
    };
    const auto aim = GENERATE(Scatter{0, 10}, Scatter{1, 10}, Scatter{10, 14}, Scatter{5, 16}, Scatter{64, 4});
    CAPTURE(aim.counter);
    gun.flags = weapon_flag::indirectClass;
    shooter->position.facing = board::standing(4);
    Tile * ridge = mapTile(session->map, 10, 12);
    REQUIRE(ridge);
    ridge->feature = 0x40;
    game->random.counter = aim.counter;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = {.x = 10, .y = 14}}));
    REQUIRE(battle->shotCount == 1);
    const Projectile & shot = battle->shots.front();
    REQUIRE(shot.area > 0);
    const Position expected{.x = aim.column, .y = 14};
    CHECK(sameTile(shot.tile, expected));
    CHECK(sameTile(battle->areaFocus, expected));
}
