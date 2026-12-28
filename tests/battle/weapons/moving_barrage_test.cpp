#include "battle/turn/turn.hpp"
#include "battle/weapons/moving_barrage.hpp"
#include "battle/weapons/weapon_effects.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/moving_barrages.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>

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

        battle->timing.movingBarrage.fill({.ms = {frameMs}, .count = 1});

        for (Tile & tile : session->map.tiles.view())
        {
            tile.terrain = road;
        }
    }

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

TEST_CASE_METHOD(MovingBarrages, "LaunchPulsaRokkit_Should_ReturnShot_If_TargetIsTooClose", "[battle][weapons]")
{
    shooter->shotsRemaining = 0;
    Projectile shot{.weapon = &gun, .tile = target->position};
    CHECK_FALSE(weapon::launchPulsaRokkit(*game, *shooter, shot));
    CHECK(shooter->shotsRemaining == weapon_bank::cost(weapon_bank::oneShot));
}

TEST_CASE_METHOD(MovingBarrages, "LaunchPulsaRokkit_Should_LandInsideMap", "[battle][weapons]")
{
    shooter->position = {.x = 1, .y = 1};
    Projectile shot{.weapon = &gun, .tile = {.x = 22, .y = 14}};
    battle->timing.missiles.front().key = gun.primary = 1;
    REQUIRE(weapon::launchPulsaRokkit(*game, *shooter, shot));
    CHECK(mapTile(session->map, shot.tile.x, shot.tile.y) != nullptr);
}

TEST_CASE_METHOD(MovingBarrages, "LandPulsaRokkit_Should_PlaceMovingBarrageWhereShotLands", "[battle][weapons]")
{
    const Projectile shot{.weapon = &gun, .tile = centre, .data = PulsaShot{}};
    weapon::landPulsaRokkit(*game, shot);
    REQUIRE(battle->movingBarrageCount == 1);
    CHECK(battle->movingBarrages.front().centre.x == centre.x);
    CHECK(battle->movingBarrages.front().centre.y == centre.y);
}

TEST_CASE_METHOD(MovingBarrages, "LandPulsaRokkit_Should_PlaceNothing_If_ShotLeavesMap", "[battle][weapons]")
{
    const Projectile shot{.weapon = &gun, .tile = centre, .data = PulsaShot{.offMap = true}};
    weapon::landPulsaRokkit(*game, shot);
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

TEST_CASE_METHOD(MovingBarrages, "ArmMovingBarrages_Should_WaitForOwner", "[battle][weapons]")
{
    const MovingBarrage & own = addMovingBarrage(MovingBarrageStage::Dormant, 0);
    const MovingBarrage & other = addMovingBarrage(MovingBarrageStage::Dormant, 1);
    CHECK(armMovingBarrages(*battle, 0, false) == 1);
    CHECK(own.stage == MovingBarrageStage::Armed);
    CHECK(other.stage == MovingBarrageStage::Dormant);
}

TEST_CASE_METHOD(MovingBarrages, "ArmMovingBarrages_Should_ArmEveryMovingBarrage_If_ActivationsAlternate", "[battle][weapons]")
{
    addMovingBarrage(MovingBarrageStage::Dormant, 0);
    addMovingBarrage(MovingBarrageStage::Dormant, 1);
    CHECK(armMovingBarrages(*battle, 0, true) == 2);
}

TEST_CASE_METHOD(MovingBarrages, "PollMovingBarrages_Should_StartOneMovingBarrageAtATime", "[battle][weapons]")
{
    const MovingBarrage & first = addMovingBarrage(MovingBarrageStage::Armed);
    const MovingBarrage & second = addMovingBarrage(MovingBarrageStage::Armed);
    game->now = 1000;
    pollMovingBarrages(*game);
    pollMovingBarrages(*game);
    CHECK(first.stage == MovingBarrageStage::Touchdown);
    CHECK(second.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(MovingBarrages, "PollMovingBarrages_Should_PauseBetweenMovingBarrages", "[battle][weapons]")
{
    const MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Armed);
    game->now = 1000;
    battle->lastEffect = 500;
    pollMovingBarrages(*game);
    CHECK(barrage.stage == MovingBarrageStage::Armed);
}

TEST_CASE_METHOD(MovingBarrages, "PollMovingBarrages_Should_HandOverPhase_If_NoMovingBarrageIsLeft", "[battle][weapons]")
{
    game->now = 1000;
    pollMovingBarrages(*game);
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(MovingBarrages, "PollMovingBarrages_Should_MoveRoutedUnits_If_AnyAreWaiting", "[battle][weapons]")
{
    game->now = 1000;
    battle->activity.activateMovingBarrages(true);
    pollMovingBarrages(*game);
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_PlaceMovingBarrage_If_PulsaRokkitLands", "[battle][weapons]")
{
    gun.flags = weapon_flag::specialClass;
    battle->shots.front() = {.weapon = &gun, .tile = centre, .flight = {.remaining = 1, .sheet = -1}, .data = PulsaShot{}};
    battle->shotCount = 1;
    advanceProjectiles(*game, 1);
    CHECK(battle->shotCount == 0);
    CHECK(battle->movingBarrageCount == 1);
}
