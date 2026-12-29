#include "battle/weapons/launch.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>
#include <variant>

using test_support::TwoUnits;

TEST_CASE_METHOD(TwoUnits, "Launch_Should_FireOrdinaryShot_If_EffectIsMissing", "[battle][weapons]")
{
    gun.flags = weapon_flag::specialClass | 5U;
    weapon::launch(*game, *shooter, target, 0, -1, nullptr);
    REQUIRE(battle->shotCount == 1);
    const Projectile & shot = battle->shots.front();
    CHECK(shot.area == 0);
    CHECK(shot.flight.travelStep == Flight::shotStep);
    CHECK(std::holds_alternative<std::monostate>(shot.data));
}

TEST_CASE_METHOD(TwoUnits, "Launch_Should_ReturnScatteredTile_If_AreaWeaponFiresAtTile", "[battle][weapons]")
{
    gun.flags = weapon_flag::indirectClass;
    Position tile = {.x = 12, .y = 14};
    weapon::launch(*game, *shooter, nullptr, 0, -1, &tile);
    REQUIRE(battle->shotCount == 1);
    const Projectile & shot = battle->shots.front();
    CHECK(shot.area > 0);
    CHECK(((shot.tile.x == tile.x) && (shot.tile.y == tile.y)));
}
