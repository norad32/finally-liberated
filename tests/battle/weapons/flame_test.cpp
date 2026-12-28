#include "battle/weapons/launch.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>

namespace
{

// The shooter faces south, towards the target four tiles away.
struct Flame : test_support::Impact
{
    Flame()
    {
        gun.flags = weapon_flag::specialClass | 3U;
        gun.range = 5;
        shooter->position.facing = board::standing(4);
    }

    void fire()
    {
        weapon::launch(*game, *shooter, target, 0, -1, nullptr);

        for (int i = 0; (i < 1000) && (battle->shotCount != 0); i++)
        {
            advanceProjectiles(*game, 10);
        }

        REQUIRE(battle->shotCount == 0);
    }

    // Not every flame hits.
    void fireOften()
    {
        for (int i = 0; i < 20; i++)
        {
            fire();
        }
    }

    Unit & addFoe(Position position) { return add(foe, 1, position); }
};

} // namespace

TEST_CASE_METHOD(Flame, "Flame_Should_BurnUnitsOnTheWay", "[battle][weapons]")
{
    const Unit & first = addFoe({.x = 10, .y = 11});
    const Unit & friendly = add(type, 0, {.x = 10, .y = 12});
    fireOften();
    CHECK(first.isDestroyed());
    CHECK(friendly.isDestroyed());
    CHECK(target->isDestroyed());
    CHECK_FALSE(shooter->isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_EndAtItsRange", "[battle][weapons]")
{
    const Unit & last = addFoe({.x = 10, .y = 15});
    const Unit & beyond = addFoe({.x = 10, .y = 16});
    fireOften();
    CHECK(last.isDestroyed());
    CHECK_FALSE(beyond.isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_BurnBesideItsTip_If_TwoTilesFromShooter", "[battle][weapons]")
{
    const Position farTile{.x = 10, .y = 14};
    const Position nearTile{.x = 10, .y = 11};
    const Unit & beside = addFoe(board::adjacent(farTile, 7));
    const Unit & besideShooter = addFoe(board::adjacent(nearTile, 7));
    fireOften();
    CHECK(beside.isDestroyed());
    CHECK_FALSE(besideShooter.isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_SpareAircraftInTheAir", "[battle][weapons]")
{
    target->flags |= unit_flag::aircraft;
    target->altitude = 64;
    fireOften();
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_HitLargeUnitOnce_If_ItCoversSeveralTiles", "[battle][weapons]")
{
    makeTitan();
    titan.flags |= unit_type_flag::wide;
    int most = 0;

    for (int i = 0; i < 20; i++)
    {
        target->damage = 0;
        fire();
        most = std::max(most, target->damage);
    }

    CHECK(most == 1);
}

TEST_CASE_METHOD(Flame, "Flame_Should_LeaveFiresThatGoOut", "[battle][weapons]")
{
    battle->timing.fire = {.ms = {50, 50}, .count = 2};
    battle->timing.embers.fill({.ms = {50}, .count = 1});
    fire();
    REQUIRE_FALSE(battle->fires.empty());

    for (int i = 0; (i < 1000) && !battle->fires.empty(); i++)
    {
        advanceProjectiles(*game, 10);
    }

    CHECK(battle->fires.empty());
}
