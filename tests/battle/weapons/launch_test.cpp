#include "battle/weapons/launch.hpp"
#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using test_support::Skirmish;

TEST_CASE_METHOD(Skirmish, "Launch_Should_FireOrdinaryShot_If_EffectIsMissing", "[battle][weapons]")
{
    gun.flags = GENERATE(weapon_flag::effectClass | weapon_flag::weirdboyTower,
                         weapon_flag::specialClass | 3U,
                         weapon_flag::specialClass | 5U,
                         weapon_flag::specialClass | 6U);
    combat_effects::launch(game.get(), shooter, target, 0, -1, nullptr);
    REQUIRE(battle->shot_count == 1);
    const Projectile & shot = battle->shots.front();
    CHECK((shot.missile == Missile::None));
    CHECK(shot.area == 0);
    CHECK_FALSE(shot.pulsa);
    CHECK_FALSE(shot.lift);
}

TEST_CASE_METHOD(Skirmish, "Launch_Should_ReturnScatteredTile_If_AreaWeaponFiresAtTile", "[battle][weapons]")
{
    gun.flags = weapon_flag::indirectClass;
    Position tile = {.x = 12, .y = 14};
    combat_effects::launch(game.get(), shooter, nullptr, 0, -1, &tile);
    REQUIRE(battle->shot_count == 1);
    const Projectile & shot = battle->shots.front();
    CHECK(shot.area > 0);
    CHECK(((shot.cell.x == tile.x) && (shot.cell.y == tile.y)));
}
