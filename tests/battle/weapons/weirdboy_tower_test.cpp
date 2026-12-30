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
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

struct TowerShot : test_support::Impact
{
    static constexpr uint32_t tower = weapon_flag::effectClass | weapon_flag::weirdboyTower;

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
    gun.flags = tower;
    addSquad(0, 2);
    addSquad(0, 3);
    addSquad(1, 2);
    shooter->position.facing = board::standing(4);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    CHECK(battle->sparks.size() == 2);

    for (int i = 0; (i < 1000) && !battle->sparks.empty(); i++)
    {
        advanceProjectiles(*game, 10);
    }

    CHECK(battle->sparks.empty());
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

    // The radius is random. In one of three explosions, it doesn't reach the next tile.
    for (int i = 0; (i < 50) && !friendly.isDestroyed(); i++)
    {
        shooter->flags &= ~unit_flag::destroyed;
        shooter->detached = false;
        explode();
    }

    CHECK(friendly.isDestroyed());
    CHECK(hostile.isDestroyed());
    CHECK_FALSE(distant.isDestroyed());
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
    recordEvents();
    battle->timing.missiles.front().key = gun.primary = 1;
    battle->timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
    timing->recoil.front().fill({.ms = {100}, .count = 1});
    land(tower).flight = {.remaining = 20, .sheet = 0, .steps = 5};
    releaseMisses(*battle);
    REQUIRE(battle->shotCount == 0);
    advanceProjectiles(*game, 20);
    CHECK(std::ranges::count(events, Event{battle_event::TowerDischarged{.unitIndex = 0}}) == 1);
    CHECK(shooter->recoil != 0);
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
