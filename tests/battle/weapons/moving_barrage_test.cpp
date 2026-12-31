#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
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
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>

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

    void fire(int range, int row = 0)
    {
        battle->timing.missiles.front().key = gun.primary = 1;
        shooter->position = {.x = 10, .y = row, .facing = board::standing(range < 0 ? 0 : 4)};
        target->position = {.x = 10, .y = row + range};
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    }

    void fireIntoField(int range, int column, int row)
    {
        gun.flags |= weapon_flag::indirect;
        battle->timing.missiles.front().key = gun.primary = 1;
        shooter->position = {.x = column, .y = row, .facing = board::standing(range < 0 ? 0 : 4)};
        const Position point{.x = column, .y = row + range};
        weapon::markVortex(session->map, point);
        REQUIRE(submit(*game, battle_order::FireAtLocation{.tile = point}));
        REQUIRE(battle->shotCount == 1);
    }

    void land(bool offMap, int direction = 0)
    {
        battle->shots.front() = {
            .weapon = &gun,
            .tile = centre,
            .flight = {.remaining = 1, .sheet = -1, .angle = direction},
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

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_StopANorthboundOvershootAtTheFirstRowBeyondTheMap", "[battle][weapons]")
{
    game->random.counter = 3;
    fire(-16, 16);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.y == -1);
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_StopAnOvershootingRokkitAtEitherEndOfTheRow", "[battle][weapons]")
{
    const bool east = GENERATE(false, true);
    CAPTURE(east);
    session->map.width = 33;
    session->map.tiles.allocate(size_t{33} * size);
    REQUIRE(session->map.tiles);
    battle->timing.missiles.front().key = gun.primary = 1;
    shooter->position = {.x = east ? 0 : 32, .y = 10, .facing = board::standing(east ? 2 : 6)};
    target->position = {.x = east ? 32 : 0, .y = 10};
    game->random.counter = 3;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    CHECK(sameTile(battle->shots.front().tile, target->position));
    CHECK_FALSE(std::get<PulsaShot>(battle->shots.front().data).offMap);
}

TEST_CASE_METHOD(MovingBarrages, "Fire_Should_LoseARokkitAimedBeyondTheNorthernMargin", "[battle][weapons]")
{
    const int row = GENERATE(-2, -1, 0);
    CAPTURE(row);
    fire(-12, row + 12);
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().tile.y == (row == -2 ? -1 : row));
    CHECK(std::get<PulsaShot>(battle->shots.front().data).offMap == (row == -2));
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_SteerThePulsaRokkitSouthOutOfANorthernField", "[battle][weapons]")
{
    game->random.counter = 0;
    fireIntoField(-12, 10, 12);
    CHECK(sameTile(battle->shots.front().tile, {.x = 10, .y = 2}));
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_SteerThePulsaRokkitEastOutOfAWesternField", "[battle][weapons]")
{
    game->random.counter = 0;
    fireIntoField(12, 0, 0);
    CHECK(sameTile(battle->shots.front().tile, {.x = 4, .y = 12}));
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_KeepTheRokkitOnTheMap_If_VorticesCoverTheWholeRow", "[battle][weapons]")
{
    session->map.width = 72;
    session->map.tiles.allocate(size_t{72} * size);
    REQUIRE(session->map.tiles);
    for (int column = 2; column < session->map.width; column += 4)
    {
        weapon::markVortex(session->map, {.x = column, .y = 12});
    }
    game->random.counter = 0;
    fireIntoField(12, 0, 0);
    const Projectile & shot = battle->shots.front();
    REQUIRE(mapTile(session->map, shot.tile.x, shot.tile.y));
    CHECK(shot.tile.y == 12);
    CHECK_FALSE(std::get<PulsaShot>(shot.data).offMap);
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_LoseAPulsaRokkitScatteredPastTheEasternEdge", "[battle][weapons]")
{
    game->random.counter = 5;
    fireIntoField(12, 22, 0);
    CHECK(battle->shots.front().tile.x == 23);
    CHECK(std::get<PulsaShot>(battle->shots.front().data).offMap);
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_LoseAPulsaRokkitScatteredPastTheSouthernMargin", "[battle][weapons]")
{
    game->random.counter = 4;
    fireIntoField(12, 10, 4);
    CHECK(battle->shots.front().tile.y == 16);
    CHECK(std::get<PulsaShot>(battle->shots.front().data).offMap);
}

TEST_CASE_METHOD(MovingBarrages, "FireAtLocation_Should_SteerInwardsBeyondRowOrColumnSixtySeven", "[battle][weapons]")
{
    const bool east = GENERATE(false, true);
    CAPTURE(east);
    session->map.width = session->map.height = 80;
    session->map.tiles.allocate(size_t{80} * 80);
    REQUIRE(session->map.tiles);
    game->random.counter = 0;
    fireIntoField(12, east ? 68 : 10, east ? 0 : 56);
    const Position expected = east ? Position{.x = 64, .y = 12} : Position{.x = 10, .y = 66};
    CHECK(sameTile(battle->shots.front().tile, expected));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_ChooseTheLandingPoseFromTheRokkitsDirection", "[battle][weapons]")
{
    constexpr std::array<int, 8> poses{3, 1, 1, 1, 3, 2, 2, 2};
    const int direction = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
    CAPTURE(direction);
    land(false, direction);
    REQUIRE(battle->movingBarrageCount == 1);
    CHECK(battle->movingBarrages.front().action == poses.at(direction));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceProjectiles_Should_StopAddingMovingBarragesAtCapacity", "[battle][weapons]")
{
    const int count = GENERATE(511, 512);
    CAPTURE(count);
    battle->movingBarrageCount = count;
    land(false);
    CHECK(battle->movingBarrageCount == 512);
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

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_LeaveAnOverlappingField_If_APulseCollapses", "[battle][weapons]")
{
    constexpr Position neighbour{.x = 18, .y = 17};
    weapon::markVortex(session->map, {.x = 18, .y = 16});
    REQUIRE(terrain(neighbour) == board::barrageTerrain);
    REQUIRE(terrain(centre) == road);
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    advanceMovingBarrages(*game, frameMs);
    CHECK(terrain(neighbour) == board::barrageTerrain);
    CHECK(terrain(centre) == road);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_RestoreAnEdgeTile_If_ThePulseEnds", "[battle][weapons]")
{
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.centre = {.x = 0, .y = 0};
    detonate(barrage);
    REQUIRE(terrain({.x = 0, .y = 0}) == board::barrageTerrain);
    advanceMovingBarrages(*game, frameMs);
    CHECK(terrain({.x = 0, .y = 0}) == road);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_DetonateOnTheTickAfterTouchdown", "[battle][weapons]")
{
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.state = 0;
    advanceMovingBarrages(*game, frameMs);
    advanceMovingBarrages(*game, frameMs);
    REQUIRE(terrain(centre) == road);
    advanceMovingBarrages(*game, 1);
    CHECK(terrain(centre) == board::barrageTerrain);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_KeepOnlyContinuingPulsesForTheNextTurn", "[battle][weapons]")
{
    const int state = GENERATE(0, 1, 2, 3, 4, 5);
    CAPTURE(state);
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.state = state;
    detonate(barrage);
    advanceMovingBarrages(*game, frameMs);
    if ((state == 0) || (state == 5))
    {
        CHECK(battle->movingBarrageCount == 0);
        return;
    }

    REQUIRE(battle->movingBarrageCount == 1);
    advanceMovingBarrages(*game, frameMs);
    advanceMovingBarrages(*game, frameMs);
    CHECK(barrage.stage == MovingBarrageStage::Dormant);
    CHECK(barrage.radius == 2);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_PushTheSecondRingOnTheNextPulse", "[battle][weapons]")
{
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.state = 1;
    target->position = {.x = 18, .y = 16};
    detonate(barrage);
    REQUIRE(battle->pushCount == 0);
    advanceMovingBarrages(*game, frameMs);
    REQUIRE(battle->movingBarrageCount == 1);
    detonate(barrage);
    CHECK(battle->pushCount == 1);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_KeepLoopingBetweenPulses", "[battle][weapons]")
{
    const auto stage = GENERATE(MovingBarrageStage::Dormant, MovingBarrageStage::Armed);
    const int elapsed = GENERATE(29, 30, 31);
    CAPTURE(stage, elapsed);
    battle->timing.movingBarrage.front() = {.ms = {10, 20}, .count = 2};
    MovingBarrage & barrage = addMovingBarrage(stage);
    advanceMovingBarrages(*game, 1);
    advanceMovingBarrages(*game, elapsed);
    CHECK(barrage.frame == (elapsed < 30 ? 1 : 0));
    CHECK(barrage.stage == stage);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_SpareAnEmbarkedUnitInsideTheField", "[battle][weapons]")
{
    target->flags |= unit_flag::embarked;
    target->position = centre;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    CHECK(battle->pushCount == 0);
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_StopThePushAtImpassableGround", "[battle][weapons]")
{
    target->position = centre;
    for (Tile & tile : session->map.tiles.view())
    {
        tile.terrain = board::impassableTerrain;
    }
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    REQUIRE(battle->pushCount == 1);
    CHECK(sameTile(target->position, centre));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_PinAVehicleAgainstTheNorthernEdge", "[battle][weapons]")
{
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.centre = {.x = 10, .y = -3};
    target->position = {.x = 10, .y = -4};
    game->random.counter = 0;
    detonate(barrage);
    REQUIRE(battle->pushCount == 1);
    CHECK(sameTile(target->position, {.x = 10, .y = -4}));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_ThrowVehiclesSoonerDuringAContinuingPulse", "[battle][weapons]")
{
    const int state = GENERATE(0, 1, 4, 5);
    CAPTURE(state);
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Touchdown);
    barrage.state = state;
    target->position = centre;
    detonate(barrage);
    REQUIRE(battle->pushCount == 1);
    const int pause = (state == 0 || state == 5) ? 850 : 300;
    advanceMovingBarrages(*game, pause - frameMs - 1);
    const auto & push = battle->pushes.at(1);
    REQUIRE_FALSE(push.drop.has_value());
    advanceMovingBarrages(*game, 1);
    CHECK_FALSE(push.drop.has_value());
    advanceMovingBarrages(*game, 1);
    CHECK(push.drop.has_value());
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_RotateAThrownVehicleOneFacingEitherWay", "[battle][weapons]")
{
    const auto counter = GENERATE(0U, 2U);
    CAPTURE(counter);
    target->position = centre;
    game->random.counter = counter;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    REQUIRE(battle->pushCount == 1);
    CHECK(battle->pushes.at(1).flight.angle == (counter == 0 ? 1 : 7));
}

TEST_CASE_METHOD(MovingBarrages, "AdvanceMovingBarrages_Should_ThrowASquadFromGroundLevel", "[battle][weapons]")
{
    foe.flags = unit_type_flag::infantry;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays.fill(1);
    target->position = centre;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    REQUIRE(battle->pushCount == 1);
    CHECK(battle->pushes.at(1).flight.height == 0);
}

TEST_CASE_METHOD(MovingBarrages,
                 "AdvanceMovingBarrages_Should_WaitForTheLastPushedUnitBeforeStartingTheInterval",
                 "[battle][weapons]")
{
    target->position = centre;
    battle->effectBusy = true;
    detonate(addMovingBarrage(MovingBarrageStage::Touchdown));
    advanceMovingBarrages(*game, frameMs);
    REQUIRE(battle->movingBarrageCount == 0);
    REQUIRE(battle->effectBusy);
    target->detached = true;
    game->now = 1200;
    advanceMovingBarrages(*game, frameMs);
    CHECK_FALSE(battle->effectBusy);
    CHECK(battle->lastEffect == 1200);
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

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_ResumeAnArmedPulseAtTheNextAvailableFrame", "[battle][weapons]")
{
    const int frame = GENERATE(0, 1, 2);
    CAPTURE(frame);
    battle->timing.movingBarrage.front() = {.ms = {10, 20, 30}, .count = 3};
    addMovingBarrage(MovingBarrageStage::Dormant);
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Armed);
    barrage.frame = frame;
    barrage.delay = 5;
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    poll();
    REQUIRE(barrage.stage == MovingBarrageStage::Touchdown);
    CHECK(barrage.frame == (frame == 2 ? 0 : frame + 1));
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_RestartThePulseAfterADifferentPose", "[battle][weapons]")
{
    battle->timing.movingBarrage.front() = {.ms = {10, 20, 30}, .count = 3};
    MovingBarrage & barrage = addMovingBarrage(MovingBarrageStage::Armed);
    barrage.action = 4;
    barrage.frame = 1;
    barrage.delay = 5;
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    poll();
    REQUIRE(barrage.stage == MovingBarrageStage::Touchdown);
    CHECK(barrage.frame == 0);
}

TEST_CASE_METHOD(MovingBarrages, "DispatchActivity_Should_ReturnToTheSelectedUnitAfterTheLastField", "[battle][weapons]")
{
    const bool selected = GENERATE(false, true);
    CAPTURE(selected);
    recordEvents();
    battle->noSelection = !selected;
    game->now = 1000;
    battle->activity.activateMovingBarrages(false);
    poll();
    CHECK(std::ranges::contains(events, Event{battle_event::LocationActed{.location = shooter->position}}) == selected);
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
