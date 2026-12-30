#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE_METHOD(test_support::Impact, "FireAtLocation_Should_DeflectABarrageOnlyInsideADeflectorShield", "[battle][weapons]")
{
    const bool shielded = GENERATE(false, true);
    const auto counter = GENERATE(0U, 1U);
    CAPTURE(shielded, counter);
    gun.flags = shell;
    shooter->position.facing = board::standing(4);
    battle->deflectorShields = true;
    Tile * tile = mapTile(session->map, 10, 13);
    REQUIRE(tile);
    tile->feature = shielded ? 8 : 0;
    game->random.counter = counter;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = {10, 13}}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().redirected == (shielded && (counter == 1)));
}

TEST_CASE_METHOD(test_support::Impact, "FireAtLocation_Should_IgnoreDeflectorShieldsForATitanBarrage", "[battle][weapons]")
{
    gun.flags = shell;
    shooter->flags |= unit_flag::titan;
    shooter->weaponSlots.front() = &gun;
    shooter->quantity.front() = 1;
    shooter->position.facing = board::standing(4);
    battle->deflectorShields = true;
    Tile * tile = mapTile(session->map, 10, 13);
    REQUIRE(tile);
    tile->feature = 8;
    game->random.counter = 1;
    REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = {10, 13}}));
    REQUIRE(battle->shotCount == 1);
    CHECK_FALSE(battle->shots.front().redirected);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HitUnitAtCentre_If_ShellLands", "[battle][weapons]")
{
    land(shell).area = 10;
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_SpareDistantUnits_If_ShellLands", "[battle][weapons]")
{
    land(shell).area = 10;
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_HitNothing_If_ShellWasDeflectedOffTheMap",
                 "[battle][weapons]")
{
    land(shell).area = 0;
    resolve();
    CHECK(battle->shotCount == 0);
    CHECK(battle->blastCount == 0);
    CHECK_FALSE(destroyed());
}
