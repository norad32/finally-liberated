#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/timing.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/surface.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>

namespace
{

struct BattleActivities : test_support::TwoUnits
{
    static constexpr int south = 4;
    static constexpr int reserve = 3;
    uint32_t now{};

    BattleActivities()
    {
        // Paved ground keeps blasts from leaving craters.
        std::ranges::fill(session->map.tiles.view(), Tile{.terrain = board::difficultTerrain});
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        add(foe, 1, {.x = 20, .y = 20});
        add(type, 0, {.x = 2, .y = 20});
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 4;
        shooter->movementPoints = 8;
        shooter->position.facing = board::standing(south);
        timing->idle.fill({.ms = 100});
        timing->drive.front().fill({.steps = {{{.ms = 10, .dy = 1}}}, .count = 1});
        session->zoom = 2; // The whole map fits, so the view never pans.
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        game->screen = Screen::Battle;
        battle->speed = 1;
        game->timers.schedule(battle->activityTimer, battle, 200, 0);
        game->timers.schedule(battle->animation, battle, 10, 0);
    }

    void readyReserve()
    {
        session->units.at(reserve).movementPoints = 8;
        session->units.at(reserve).shotsRemaining = 1;
    }

    Projectile & launch(int victim, combat::ImpactResult result, int delay)
    {
        Projectile & shot = battle->shots.at(battle->shotCount++);
        shot = Projectile{.weapon = &gun, .target = victim, .flight = {.remaining = delay, .sheet = -1}};
        shot.tile = session->units.at(victim).position;
        shot.land(result);
        return shot;
    }

    void run(uint32_t duration)
    {
        for (const uint32_t end = now + duration; now < end;)
        {
            now += 10;
            pollGame(game.get(), now);
        }
    }

    // Returns false if the activity never comes.
    bool runUntil(BattleActivity activity)
    {
        constexpr uint32_t limit = 5000;

        for (const uint32_t end = now + limit; (now < end) && (!battle->activity.is(activity));)
        {
            run(10);
        }

        return battle->activity.is(activity);
    }
};

constexpr auto penetrated = combat::ImpactResult::Penetrated;
constexpr auto stopped = combat::ImpactResult::Stopped;

} // namespace

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_Pause_If_ShotLands", "[battle][battle-activity]")
{
    launch(1, stopped, 10);
    advanceProjectiles(*game, 10);
    CHECK(battle->activity.is(BattleActivity::Pause));
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_StayUnitDone_If_AnotherShotLandsAfterSelectedUnitIsLost",
                 "[battle][battle-activity]")
{
    launch(0, penetrated, 10);
    launch(1, stopped, 20);
    advanceProjectiles(*game, 10);
    REQUIRE(battle->activity.is(BattleActivity::UnitDone));
    advanceProjectiles(*game, 10);
    CHECK(battle->activity.is(BattleActivity::UnitDone));
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_ReturnToIdle_If_AnotherUnitCanActAfterLoss",
                 "[battle][battle-activity]")
{
    readyReserve();
    launch(0, penetrated, 10);
    REQUIRE(runUntil(BattleActivity::UnitDone));
    REQUIRE(runUntil(BattleActivity::Idle));
    CHECK(session->selected == reserve);
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_StayWithDetachment_If_ItsRemainingUnitsHaveActed",
                 "[battle][battle-activity]")
{
    launch(0, penetrated, 10);
    REQUIRE(runUntil(BattleActivity::UnitDone));
    REQUIRE(runUntil(BattleActivity::Idle));
    CHECK(session->selected == reserve);
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_SelectSecondRemainingUnit_If_SelectedUnitIsLost",
                 "[battle][battle-activity]")
{
    readyReserve();
    add(type, 0, {.x = 4, .y = 20}).movementPoints = 8;
    launch(0, penetrated, 10);
    REQUIRE(runUntil(BattleActivity::UnitDone));
    REQUIRE(runUntil(BattleActivity::Idle));
    CHECK(session->selected == reserve + 1);
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_HandOver_If_LastDetachmentThatCouldActIsLost",
                 "[battle][battle-activity]")
{
    session->units.at(reserve).detachment = 1;
    launch(0, penetrated, 10);
    REQUIRE(runUntil(BattleActivity::UnitDone));
    CHECK(runUntil(BattleActivity::Handover));
}

TEST_CASE_METHOD(BattleActivities,
                 "BattleActivity_Should_HandOver_If_MovementOfRoutedUnitsIsInterrupted",
                 "[battle][battle-activity]")
{
    session->armies.front().human = session->armies.at(1).human = true;
    session->currentPlayer = 1;
    battle->activity.rest();
    CHECK(runUntil(BattleActivity::Handover));
}

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_ReturnToIdle_If_VehicleArrives", "[battle][battle-activity]")
{
    REQUIRE(submit(*game, battle_order::Move{.goal = {.x = 10, .y = 12}}));
    REQUIRE(battle->activity.is(BattleActivity::Moving));
    REQUIRE(runUntil(BattleActivity::Idle));
    CHECK(shooter->position.y == 12);
}

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_LeaveMoving_If_SnapFireHitsUnitOnItsWay", "[battle][battle-activity]")
{
    foe.count = 1;
    foe.weaponsInSlot.front() = 1;
    foe.baseHitChance.front() = 80;
    foe.weapon.front() = &gun;
    readyReserve();
    target->position = {.x = 10, .y = 17, .facing = board::standing(0)};
    target->shotsRemaining = target->snapFireShots = 1;
    type.armour.front() = {10, 10, 10, 10, 10};
    shooter->flags |= unit_flag::acted;
    REQUIRE(submit(*game, battle_order::Move{.goal = {.x = 10, .y = 13}}));
    bool reacted = false;

    for (int i = 0; (i < 500) && !reacted; i++)
    {
        run(10);
        reacted = battle->reacting;
    }

    REQUIRE(reacted);
    CHECK(!battle->activity.is(BattleActivity::Moving));
    REQUIRE(runUntil(BattleActivity::Idle));
    CHECK_FALSE(battle->reacting);
}

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_StayBarrage_If_MissileHopsOn", "[battle][battle-activity]")
{
    Projectile & shot = launch(1, combat::ImpactResult::None, 1);
    gun.flags = weapon_flag::specialClass | 1U;
    shot.data = BarrageShot{.hops = 1};
    advanceProjectiles(*game, 1);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->activity.is(BattleActivity::Barrage));
}

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_Pause_If_BarrageIsSpent", "[battle][battle-activity]")
{
    Projectile & shot = launch(1, combat::ImpactResult::None, 1);
    gun.flags = weapon_flag::specialClass | 1U;
    shot.data = BarrageShot{.hops = 2};

    for (int i = 0; (i < 200) && (battle->shotCount != 0); i++)
    {
        advanceProjectiles(*game, 10);
    }

    REQUIRE(battle->shotCount == 0);
    CHECK(battle->activity.is(BattleActivity::Pause));
}

TEST_CASE_METHOD(BattleActivities, "BattleActivity_Should_KeepRunningDelay_If_OrderStarts", "[battle][battle-activity]")
{
    battle->activity.wait(500);
    REQUIRE(submit(*game, battle_order::Move{.goal = {.x = 10, .y = 12}}));
    run(10);
    CHECK(((battle->activity.delay() > 0) && (battle->activity.delay() < 500)));
}
