#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

// The shooter faces south, towards the target four tiles away.
struct Flame : test_support::Impact
{
    Flame()
    {
        gun.flags = weapon_flag::specialClass | weapon_flag::ignoresCover | 3U;
        gun.range = 5;
        type.baseHitChance.front() = 120;
        session->campaignRegimentCount = 1;
        session->armies.front().roster.experience.front() = 3;
        shooter->position.facing = board::standing(4);
    }

    void fire()
    {
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
        REQUIRE(battle->shotCount == 1);

        finishVolley();
    }

    Unit & addFoe(Position position) { return add(foe, 1, position); }
};

} // namespace

TEST_CASE_METHOD(Flame, "Fire_Should_FollowTheFlameOnlyBeyondFortyPixels", "[battle][weapons]")
{
    const auto height = GENERATE(as<int8_t>{}, 7, 8, 9);
    CAPTURE(height);
    type.offsets.front().at(2) = height;
    target->position.y = 11;
    battle->timing.flameSheet = 0;
    battle->timing.missiles.front().flight.front() = {.ms = {20}, .count = 1};
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->activity.is(BattleActivity::FollowingShotToTile) == (height == 9));
}

TEST_CASE_METHOD(Flame, "Fire_Should_TimeTheFlameToTheTargetRatherThanTheFirstTile", "[battle][weapons]")
{
    battle->timing.flameSheet = 0;
    battle->timing.missiles.front().flight.front() = {.ms = {20}, .count = 1};
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::FollowingShotToTile));
    CHECK(battle->activity.delay() == 50);
}

TEST_CASE_METHOD(Flame, "Flame_Should_BurnUnitsOnTheWay", "[battle][weapons]")
{
    const Unit & first = addFoe({.x = 10, .y = 11});
    const Unit & friendly = add(type, 0, {.x = 10, .y = 12});
    fire();
    CHECK(first.isDestroyed());
    CHECK(friendly.isDestroyed());
    CHECK(target->isDestroyed());
    CHECK_FALSE(shooter->isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_EndAtItsRange", "[battle][weapons]")
{
    const Unit & last = addFoe({.x = 10, .y = 15});
    const Unit & beyond = addFoe({.x = 10, .y = 16});
    fire();
    CHECK(last.isDestroyed());
    CHECK_FALSE(beyond.isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_BurnBesideItsTip_If_TwoTilesFromShooter", "[battle][weapons]")
{
    const Position farTile{.x = 10, .y = 14};
    const Position nearTile{.x = 10, .y = 11};
    const Unit & beside = addFoe(board::adjacent(farTile, 7));
    const Unit & besideShooter = addFoe(board::adjacent(nearTile, 7));
    fire();
    CHECK(beside.isDestroyed());
    CHECK_FALSE(besideShooter.isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_SpareFlyerInTheAir", "[battle][weapons]")
{
    target->flags |= unit_flag::flyer;
    target->altitude = 64;
    fire();
    CHECK_FALSE(target->isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_HitLargeUnitOnce_If_ItCoversSeveralTiles", "[battle][weapons]")
{
    makeTitan();
    titan.flags |= unit_type_flag::wide;
    titan.footprintByFacing.fill(1);
    fire();
    CHECK(target->hitsTaken == 1);
}

TEST_CASE_METHOD(Flame, "Flame_Should_StrikeEachInfantrySquadMember", "[battle][weapons]")
{
    makeSquad();
    fire();
    CHECK(squadMembers() == 0);
}

TEST_CASE_METHOD(Flame, "Flame_Should_StrikeACavalrySquadOnlyOnce", "[battle][weapons]")
{
    makeSquad();
    foe.flags = unit_type_flag::cavalry;
    fire();
    CHECK(squadMembers() == 4);
}

TEST_CASE_METHOD(Flame, "Flame_Should_SpareTheShootersOwnExtendedFootprint", "[battle][weapons]")
{
    type.flags = unit_type_flag::vehicle | unit_type_flag::wide;
    type.footprintByFacing.at(4) = 0x10;
    type.combinedFootprint = 0x10;
    fire();
    REQUIRE(target->isDestroyed());
    CHECK_FALSE(shooter->isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_BurnTheInwardFlankAlongTheWesternEdge", "[battle][weapons]")
{
    shooter->position.x = 0;
    target->position.x = 0;
    const Unit & beside = addFoe({.x = 1, .y = 14});
    fire();
    CHECK(beside.isDestroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_SpendAVoidShieldBeforeDamagingTheHull", "[battle][weapons]")
{
    makeTitan();
    titan.shieldType = shield_type::voidShield;
    target->shields = 2;
    fire();
    REQUIRE(target->shieldsDown == 1);
    CHECK(target->hitsTaken == 0);
}

TEST_CASE_METHOD(Flame, "Flame_Should_StopAtTheLastRowOfTheMap", "[battle][weapons]")
{
    shooter->position.y = 17;
    target->position.y = 19;
    fire();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_LeaveHeavyArmourIntact", "[battle][weapons]")
{
    for (auto & row : foe.armour)
    {
        row.fill(120);
    }
    fire();
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(Flame, "Flame_Should_SpareTheUnit_If_TheFlameMisses", "[battle][weapons]")
{
    type.baseHitChance.front() = 0;
    fire();
    CHECK_FALSE(destroyed());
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
