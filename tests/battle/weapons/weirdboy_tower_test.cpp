#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct TowerShot : test_support::Impact
{
    static constexpr uint32_t tower = weapon_flag::effectClass | weapon_flag::weirdboyTower;

    void fire()
    {
        gun.flags = tower;
        shooter->position.facing = board::standing(4);
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    }

    Unit & addSquad(int armyIndex, int distance)
    {
        Unit & squad =
            add(armyIndex == 0 ? type : foe, armyIndex, {.x = shooter->position.x, .y = shooter->position.y + distance});
        squad.flags |= unit_flag::squad;
        squad.squadMemberDelays = {1, 1, 1, 1, 1};
        return squad;
    }

    void explode()
    {
        land(tower).data = TowerOverload{};
        resolve();
    }
};

} // namespace

TEST_CASE_METHOD(TowerShot, "Fire_Should_SendSparkFromEachUnitNearby_If_TowerFires", "[battle][weapons]")
{
    addSquad(0, 2);
    addSquad(0, 3);
    addSquad(1, 2);
    fire();
    CHECK(battle->sparks.size() == 2);

    for (int i = 0; (i < 1000) && !battle->sparks.empty(); i++)
    {
        advanceProjectiles(*game, 10);
    }

    CHECK(battle->sparks.empty());
}

TEST_CASE_METHOD(TowerShot, "Fire_Should_DrawSparksButNoPowerFromOrdinaryVehicles", "[battle][weapons]")
{
    add(type, 0, {.x = 10, .y = 7});
    addSquad(0, 2).flags |= unit_flag::embarked;
    addSquad(0, 3).flags |= unit_flag::destroyed;
    fire();
    CHECK(battle->sparks.size() == 1);
    CHECK(battle->shotCount == 2);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_LaunchTheSparkAfterItsGlowEnds", "[battle][weapons]")
{
    addSquad(0, 6);
    battle->timing.spark.front() = {.ms = {20, 30}, .count = 2};
    battle->timing.spark.back() = {.ms = {10}, .count = 1};
    game->random.counter = 0;
    fire();
    REQUIRE(battle->sparks.size() == 1);
    advanceProjectiles(*game, 249);
    REQUIRE_FALSE(battle->sparks.front().flying);
    advanceProjectiles(*game, 1);
    REQUIRE(battle->sparks.front().flying);
    advanceProjectiles(*game, 10);
    REQUIRE(battle->sparks.size() == 1);
    advanceProjectiles(*game, 200);
    CHECK(battle->sparks.empty());
}

TEST_CASE_METHOD(TowerShot, "Fire_Should_LetAnIntactShieldInterceptTheTowerVolley", "[battle][weapons]")
{
    makeTitan();
    target->shields = 1;
    game->random.counter = 0;
    fire();
    REQUIRE(battle->shotCount == 2);
    CHECK(battle->shots.front().result == combat::ImpactResult::Intercepted);
    CHECK(target->shieldsDown == 0);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_DropOneShield_If_TheTowerShotLands", "[battle][weapons]")
{
    makeTitan();
    target->shields = 2;
    land(tower).land(combat::ImpactResult::Intercepted);
    resolve();
    CHECK(target->shieldsDown == 1);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_TakeOneHullPointFromASurvivingTitan", "[battle][weapons]")
{
    makeTitan();
    land(tower).land(combat::ImpactResult::Penetrated);
    resolve();
    CHECK(target->hitsTaken == 1);
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_SkipTowerImpactsOnADestroyedUnit", "[battle][weapons]")
{
    target->flags |= unit_flag::destroyed;
    target->shields = 1;
    land(tower).land(combat::ImpactResult::Intercepted);
    resolve();
    CHECK(target->shieldsDown == 0);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_DestroyTarget_If_TowerShotPenetrates", "[battle][weapons]")
{
    land(tower).land(combat::ImpactResult::Penetrated);
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_SpareTarget_If_ArmourStopsTowerShot", "[battle][weapons]")
{
    land(tower).land(combat::ImpactResult::Stopped);
    resolve();
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_DestroyTower_If_ItHasTooMuchPower", "[battle][weapons]")
{
    explode();
    CHECK((shooter->flags & unit_flag::destroyed) != 0U);
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_KillSquadsOfBothSidesNearby_If_TowerExplodes", "[battle][weapons]")
{
    const Unit & friendly = addSquad(0, 1);
    const Unit & hostile = addSquad(1, 1);
    const Unit & distant = addSquad(1, 3);

    game->random.counter = 1;
    explode();
    CHECK(friendly.isDestroyed());
    CHECK(hostile.isDestroyed());
    CHECK_FALSE(distant.isDestroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_SpareSquadsAtTheOverloadRadius", "[battle][weapons]")
{
    const auto counter = GENERATE(0U, 5U, 1U);
    CAPTURE(counter);
    const Unit & near = addSquad(0, 1);
    const Unit & far = addSquad(1, 2);
    Unit & passenger = addSquad(0, 1);
    passenger.flags |= unit_flag::embarked;
    game->random.counter = counter;
    explode();
    CHECK(near.isDestroyed() == (counter != 0));
    CHECK(far.isDestroyed() == (counter == 1));
    CHECK_FALSE(passenger.isDestroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_SpareTheSquadOnTheTowerTileDuringAnOverload", "[battle][weapons]")
{
    const Unit & squad = addSquad(0, 0);
    game->random.counter = 1;
    explode();
    CHECK_FALSE(squad.isDestroyed());
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_ReportDischarge_If_TowerShotLeavesAfterItsWait", "[battle][weapons]")
{
    recordEvents();
    battle->timing.missiles.front().key = gun.primary = 1;
    battle->timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
    Projectile & shot = land(tower);
    shot.flight.remaining = 20;
    shot.flight.sheet = 0;
    shot.flight.steps = 5;
    const Event discharge{battle_event::TowerDischarged{.unitIndex = 0}};
    advanceProjectiles(*game, 10);
    CHECK(std::ranges::count(events, discharge) == 0);
    advanceProjectiles(*game, 10);
    CHECK(std::ranges::count(events, discharge) == 1);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_ReportDischarge_If_EveryTowerShotMisses", "[battle][weapons]")
{
    const bool standing = GENERATE(false, true);
    CAPTURE(standing);
    recordEvents();
    battle->timing.missiles.front().key = gun.primary = 1;
    battle->timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
    timing->recoil.front().fill({.ms = {100}, .count = 1});
    land(tower).flight = {.remaining = 20, .sheet = 0, .steps = 5};
    releaseMisses(*battle);
    REQUIRE(battle->shotCount == 0);
    if (!standing)
    {
        shooter->flags |= unit_flag::destroyed;
    }
    advanceProjectiles(*game, 20);
    CHECK(std::ranges::count(events, Event{battle_event::TowerDischarged{.unitIndex = 0}}) == 1);
    CHECK((shooter->recoil != 0) == standing);
}

TEST_CASE_METHOD(TowerShot, "AdvanceProjectiles_Should_ForgetNextImpact_If_MissedTowerShotLeavesMap", "[battle][weapons]")
{
    gun.flags = tower;
    battle->trails.front() = Projectile{.weapon = &gun, .flight = {.remaining = 1, .sheet = -1}};
    battle->trailCount = 1;
    resolve();
    CHECK(battle->trailCount == 0);
    CHECK(battle->impactForgotten);
}
