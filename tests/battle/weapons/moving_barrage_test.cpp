#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace
{

// Every frame of an energy moving barrage lasts ten milliseconds.
struct MovingBarrages : test_support::TwoUnits
{
    static constexpr int frameMs = 10;
    static constexpr int endingState = 5;
    static constexpr int road = 2;
    static constexpr Position centre{.x = 18, .y = 18};

    MovingBarrages()
    {
        foe.flags = unit_type_flag::vehicle;
        gun.flags = weapon_flag::specialClass;

        battle->timing.movingBarrage.fill({.ms = {frameMs}, .count = 1});

        for (Tile & tile : session->map.tiles.view())
        {
            tile.terrain = road;
        }
    }

    void fire(int range)
    {
        battle->timing.missiles.front().key = gun.primary = 1;
        shooter->position = {.x = 10, .y = 0, .facing = board::standing(4)};
        target->position = {.x = 10, .y = range};
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    }

    void land(bool offMap)
    {
        battle->shots.front() = {
            .weapon = &gun,
            .tile = centre,
            .flight = {.remaining = 1, .sheet = -1},
            .data = PulsaShot{.offMap = offMap},
        };
        battle->shotCount = 1;
        advanceProjectiles(*game, 1);
        REQUIRE(battle->shotCount == 0);
    }

    void poll() { REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue); }

    MovingBarrage & addMovingBarrage(MovingBarrageStage stage, int owner = 0)
    {
        MovingBarrage & barrage = battle->movingBarrages.at(battle->movingBarrageCount++);
        barrage =
            MovingBarrage{.weapon = &gun, .centre = centre, .owner = owner, .state = endingState, .radius = 1, .stage = stage};
        barrage.snapshot.terrain.fill(board::barrageTerrain);
        barrage.snapshot.height.fill(board::barrageTerrain);
        return barrage;
    }

    // The moving barrage lands with the first tick after its descent.
    void detonate(MovingBarrage & barrage)
    {
        barrage.stage = MovingBarrageStage::Detonate;
        advanceMovingBarrages(*game, frameMs);
    }

    [[nodiscard]] int terrain(Position position) const
    {
        return board::terrainKind(mapTile(session->map, position.x, position.y)->terrain);
    }
};

} // namespace

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_ReturnThePulsaRokkitShot_If_TargetIsTooClose", "[battle][weapons]")
{
    fire(11);
    REQUIRE(battle->shotCount == 0);
    CHECK(shooter->shotsRemaining == weapon_bank::cost(weapon_bank::oneShot));
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_LandThePulsaRokkitAtMinimumRangeBeforeTheFirstExtraDie", "[battle][weapons]")
{
    const int range = GENERATE(12, 13, 15);
    CAPTURE(range);
    fire(range);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.y == 12);
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_StopThePulsaRokkitInsideTheMapOnAnOvershoot", "[battle][weapons]")
{
    game->random.counter = 3;
    fire(16);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.y == 16);
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_NotScatterAPulsaRokkitOnOpenGround", "[battle][weapons]")
{
    game->random.counter = 5;
    fire(12);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.x == 10);
    CHECK(battle->shots.front().tile.y == 12);
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_MoveThePulsaRokkitBeyondAnExistingField", "[battle][weapons]")
{
    weapon::markVortex(session->map, {.x = 12, .y = 12});
    game->random.counter = 5;
    fire(12);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.x == 16);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_PlaceMovingBarrageWhereShotLands", "[battle][weapons]")
{
    land(false);
    REQUIRE(battle->movingBarrageCount == 1);
    CHECK(battle->movingBarrages.front().centre.x == centre.x);
    CHECK(battle->movingBarrages.front().centre.y == centre.y);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_PlaceNothing_If_ShotLeavesMap", "[battle][weapons]")
{
    land(true);
    CHECK(battle->movingBarrageCount == 0);
}

TEST_CASE_METHOD(MovingBarrages, "MarkVortex_Should_CoverCentreAndNeighbours", "[battle][weapons]")
{
    weapon::markVortex(session->map, centre);
    CHECK(terrain(centre) == board::barrageTerrain);

    for (int direction = 0; direction < board::directions; direction++)
    {
        CHECK(terrain(board::adjacent(centre, direction)) == board::barrageTerrain);
    }
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_CoverGround_If_MovingBarrageDetonates", "[battle][weapons]")
{
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    CHECK(terrain(centre) == board::barrageTerrain);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_RestoreGround_If_MovingBarrageCollapses", "[battle][weapons]")
{
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    advanceMovingBarrages(*game, frameMs);
    CHECK(battle->movingBarrageCount == 0);
    CHECK(terrain(centre) == road);
}

TEST_CASE_METHOD(MovingBarrages,
                 "AdvanceMovingBarrages_Should_ThrowUnitClear_If_MovingBarrageDetonatesBeneathIt",
                 "[battle][weapons]")
{
    target->position = centre;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    CHECK(battle->pushCount == 1);
    CHECK(staggeredDistance(centre.x, centre.y, target->position.x, target->position.y) > 1);
}

TEST_CASE_METHOD(MovingBarrages,
                 "AdvanceMovingBarrages_Should_LeaveTitanInPlace_If_MovingBarrageDetonatesBeneathIt",
                 "[battle][weapons]")
{
    target->position = centre;
    target->flags |= unit_flag::titan;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    CHECK(staggeredDistance(centre.x, centre.y, target->position.x, target->position.y) == 0);
}

TEST_CASE_METHOD(MovingBarrages, "FinishTurn_Should_WaitForTheMovingBarrageOwner", "[battle][weapons]")
{
    const MovingBarrage & own = addMovingBarrage(MovingBarrageStage::Dormant, 0);
    const MovingBarrage & other = addMovingBarrage(MovingBarrageStage::Dormant, 1);
    finishTurn(*game);
    CHECK(own.stage == MovingBarrageStage::Armed);
    CHECK(other.stage == MovingBarrageStage::Dormant);
}

TEST_CASE_METHOD(MovingBarrages, "FinishTurn_Should_ArmEveryMovingBarrage_If_InDetachmentMode", "[battle][weapons]")
{
    game->playMode = 1;
    const auto & own = addMovingBarrage(MovingBarrageStage::Dormant, 0);
    const auto & other = addMovingBarrage(MovingBarrageStage::Dormant, 1);
    finishTurn(*game);
    CHECK(own.stage == MovingBarrageStage::Armed);
    CHECK(other.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_StartOneMovingBarrageAtATime", "[battle][weapons]")
{
    const MovingBarrage & first = addMovingBarrage(MovingBarrageStage::Armed);
    const MovingBarrage & second = addMovingBarrage(MovingBarrageStage::Armed);
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    poll();
    poll();
    CHECK(first.stage == MovingBarrageStage::Touchdown);
    CHECK(second.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_PauseBetweenMovingBarrages", "[battle][weapons]")
{
    const MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Armed);
    const auto elapsed = GENERATE(749U, 750U, 751U);
    CAPTURE(elapsed);
    battle->lastEffect = 500;
    game->now = 500 + elapsed;
    battle->activity.activateMovingBarrages(false);
    poll();
    CHECK(barrage.stage == (elapsed < 750 ? MovingBarrageStage::Armed : MovingBarrageStage::Touchdown));
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_HandOverPhase_If_NoMovingBarrageIsLeft", "[battle][weapons]")
{
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    poll();
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_MoveRoutedUnits_If_AnyAreWaiting", "[battle][weapons]")
{
    game->now = 1000;
    battle->activity.activateMovingBarrages(true);
    poll();
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_PlaceMovingBarrage_If_PulsaRokkitLands", "[battle][weapons]")
{
    land(false);
    CHECK(battle->movingBarrageCount == 1);
}
