#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>

namespace
{

struct Advance : test_support::TwoUnits
{
    StepView view;

    Advance()
    {
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 4;
        shooter->movementPoints = 8;
        timing->drive.front().front() = {.steps = {{{.ms = 10, .dy = -2}}}, .count = 1};
    }

    Tile & tile(int x, int y)
    {
        Tile * result = mapTile(session->map, x, y);
        REQUIRE(result);
        return *result;
    }

    void move(int row = 9) { REQUIRE(submit(*game, battle_order::Move{.goal = {.x = 10, .y = row}})); }
    void poll() { REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue); }
    void tick() { REQUIRE(stepBattle(*game, 10, view)); }

    void finish()
    {
        for (int i = 1; (i <= 200) && !battle->activity.idle(); i++)
        {
            tick();
            if (i % 20 == 0)
            {
                poll();
            }
        }
        REQUIRE(battle->activity.idle());
    }
};

struct Flight : Advance
{
    Flight()
    {
        type.flags = unit_type_flag::flyer;
        shooter->flags |= unit_flag::flyer;
        shooter->altitude = 32;
        timing->altitude.front().front() = {.ms = 10, .dy = -1};
    }
};

} // namespace

TEST_CASE_METHOD(Advance, "Move_Should_SpendOneShotPerLoadedWeaponBankAtHalfMovement", "[battle][step]")
{
    const int points = GENERATE(3, 4, 5, 6);
    CAPTURE(points);
    shooter->flags |= unit_flag::fireAndMove;
    shooter->movementPoints = points;
    shooter->shotsRemaining = 0x3021;
    move();
    CHECK(shooter->shotsRemaining == ((points == 4) || (points == 5) ? 0x2010 : 0x3021));
}

TEST_CASE_METHOD(Advance, "Move_Should_SpendTheLastMoveOrFireShotBelowFullMovement", "[battle][step]")
{
    const int points = GENERATE(6, 7, 8);
    CAPTURE(points);
    shooter->flags |= unit_flag::moveOrFire | unit_flag::fireAndMove;
    shooter->movementPoints = points;
    move();
    CHECK(shooter->shotsRemaining == (points == 8 ? 1 : 0));
}

TEST_CASE_METHOD(Advance, "Move_Should_StopBeforeAnUnaffordableStep", "[battle][step]")
{
    const int points = GENERATE(3, 4, 5);
    CAPTURE(points);
    shooter->movementPoints = points;
    move(8);
    finish();
    CHECK(shooter->position.y == (points == 3 ? 9 : 8));
    CHECK(shooter->movementPoints == points % 2);
}

TEST_CASE_METHOD(Advance, "Move_Should_AdjustTheFirstHalfStepOnlyForAnExposedSlope", "[battle][step]")
{
    struct Crossing
    {
        uint16_t start;
        uint16_t end;
        int displacement;
    };
    const auto crossing = GENERATE(Crossing{0x80, 0x10, -24},
                                   Crossing{0x90, 0, -8},
                                   Crossing{0x80, 0, -8},
                                   Crossing{0x80, 0x80, -16},
                                   Crossing{0x80, 0x700, -16},
                                   Crossing{0x80, 0x780, -8},
                                   Crossing{0x700, 0, -8},
                                   Crossing{0x780, 0, -16});
    const bool slopes = GENERATE(false, true);
    const bool covered = GENERATE(false, true);
    CAPTURE(crossing.start, crossing.end, slopes, covered);
    session->map.sets.front().kind = slopes ? 1 : 0;
    tile(10, 10).flags = crossing.start;
    tile(10, 10).feature = covered ? 4 : 0;
    tile(10, 9).flags = crossing.end;
    timing->drive.at(1) = timing->drive.front();
    timing->drive.at(2) = timing->drive.front();
    move();
    const auto & vehicle = shooter->squadMembers.back();
    CHECK(vehicle.endY - vehicle.y == ((slopes && !covered) ? crossing.displacement : -16));
}

TEST_CASE_METHOD(Advance, "StepBattle_Should_ClimbTheLipOnArrivalAtALevelSlope", "[battle][step]")
{
    session->map.sets.front().kind = 1;
    tile(10, 9).flags = 0x80;
    timing->drive.at(1) = timing->drive.front();
    move();
    const auto & vehicle = shooter->squadMembers.back();
    const int start = vehicle.y;
    for (int i = 0; (i < 20) && shooter->position.y == 10; i++)
    {
        tick();
    }
    REQUIRE(shooter->position.y == 9);
    CHECK(vehicle.endY == start - 40);
}

TEST_CASE_METHOD(Advance, "Move_Should_FinishTurningBeforeRefusingAnUnaffordableStep", "[battle][step]")
{
    shooter->position.facing = board::standing(2);
    shooter->movementPoints = 1;
    move();
    finish();
    CHECK(board::facing(shooter->position.facing) == 0);
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == 1);
}

TEST_CASE_METHOD(Advance, "DispatchActivity_Should_StopTurning_If_TheVehicleLosesItsRemainingMovement", "[battle][step]")
{
    shooter->position.facing = board::standing(4);
    move();
    REQUIRE(shooter->route.rotating);
    shooter->movementPoints = 0;
    poll();
    CHECK(battle->activity.idle());
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Advance, "Move_Should_CarryTheDragstersShieldToItsNewPosition", "[battle][step]")
{
    type.key = unit_key::dragster;
    rebuildDeflectorShields(*session);
    REQUIRE((tile(10, 12).feature & 8U) != 0U);
    REQUIRE((tile(10, 7).feature & 8U) == 0U);
    move();
    finish();
    CHECK((tile(10, 12).feature & 8U) == 0U);
    CHECK((tile(10, 7).feature & 8U) != 0U);
}

TEST_CASE_METHOD(Advance, "Move_Should_ReleaseTheOldFootprintOfATurningVehicle", "[battle][step]")
{
    const int column = GENERATE(1, 2, 10, 22, 23);
    CAPTURE(column);
    session->zoom = 2;
    type.flags |= unit_type_flag::wide;
    type.footprintByFacing.fill(0xff);
    type.combinedFootprint = 0xff;
    shooter->position = {.x = column, .y = 10, .facing = board::standing(1)};
    REQUIRE(submit(*game, battle_order::Move{.goal = {.x = column, .y = 9}}));
    finish();
    REQUIRE(shooter->position.y == 9);
    foe.flags = unit_type_flag::infantry;
    Unit & scout = add(foe, 0, {.x = column, .y = 12});
    scout.movementPoints = 4;
    session->selected = session->unitIndex(scout);
    CHECK(withinMovement(*session, column, 11));
    CHECK_FALSE(withinMovement(*session, column, 10));
}

TEST_CASE_METHOD(Advance, "Move_Should_ClearTheOldFootprintAfterTurningForSnapFire", "[battle][step]")
{
    session->zoom = 2;
    type.flags |= unit_type_flag::wide;
    type.footprintByFacing.front() = 1;
    type.footprintByFacing.at(4) = 0x10;
    type.combinedFootprint = 0x11;
    timing->drive.front().at(4) = {.steps = {{{.ms = 10, .dy = 2}}}, .count = 1};
    shooter->flags |= unit_flag::footprintPending;
    shooter->snapFireShots = 1;
    target->flags |= unit_flag::acted;
    foe.armour.front().fill(10);
    session->selected = 1;
    battle->activity.pause(1);
    tick();
    REQUIRE(shooter->snapFireShots == 0);
    REQUIRE(board::facing(shooter->position.facing) == 4);
    finishVolley();
    battle->activity.pause(1);
    tick();
    REQUIRE(battle->activity.idle());
    session->selected = 0;
    move(11);
    finish();
    REQUIRE(shooter->position.y == 11);
    const UnitType infantry{.flags = unit_type_flag::infantry};
    Unit & scout = add(infantry, 0, {.x = 8, .y = 9});
    scout.movementPoints = 2;
    session->selected = session->unitIndex(scout);
    CHECK(withinMovement(*session, 10, 9));
}

TEST_CASE_METHOD(Advance, "WithinMovement_Should_KeepTheClickedTileInRange_If_ContactEndsBeforeTheRoutePoll", "[battle][step]")
{
    battle->activity.wait(1);
    move(5);
    REQUIRE(stepBattle(*game, 1, view));
    REQUIRE(battle->activity.idle());
    REQUIRE(shooter->position.y == 10);
    CHECK(withinMovement(*session, 10, 5));
}

TEST_CASE_METHOD(Advance, "StepBattle_Should_FinishTheCurrentBearingAfterContactEnds", "[battle][step]")
{
    const int column = GENERATE(10, 11);
    CAPTURE(column);
    battle->activity.wait(1);
    tile(11, 10).sealed = true;
    REQUIRE(submit(*game, battle_order::Move{.goal = {.x = column, .y = 9}}));
    REQUIRE(stepBattle(*game, 1, view));
    REQUIRE(battle->activity.idle());
    for (int i = 0; i < 40; i++)
    {
        tick();
    }
    CHECK(sameTile(shooter->position, Position{10, 9}));
    CHECK(shooter->movementPoints == 6);
    CHECK_FALSE(battle->finishingStep);
}

TEST_CASE_METHOD(Flight, "Move_Should_ClimbTwoLevelsAboveAnObstacleOnly_If_ItIsHigher", "[battle][step]")
{
    const int height = GENERATE(16, 32, 48, 208);
    CAPTURE(height);
    tile(10, 9).feature = static_cast<uint8_t>(height);
    move();
    CHECK(shooter->altitude == (height > 32 ? height + 32 : 32));
}

TEST_CASE_METHOD(Flight, "Move_Should_Stop_If_ClearingAnObstacleWouldReachTheCeiling", "[battle][step]")
{
    tile(10, 9).feature = 224;
    CHECK_FALSE(submit(*game, battle_order::Move{.goal = {.x = 10, .y = 9}}));
    CHECK(shooter->movementPoints == 8);
    CHECK(shooter->altitude == 32);
}

TEST_CASE_METHOD(Flight, "DispatchActivity_Should_WaitForTheClimbBeforeSpendingMovement", "[battle][step]")
{
    tile(10, 9).feature = 48;
    move();
    poll();
    REQUIRE(shooter->movementPoints == 8);
    for (int i = 0; i < 48; i++)
    {
        tick();
    }
    poll();
    CHECK(shooter->movementPoints == 7);
    finish();
    CHECK(shooter->position.y == 9);
}

TEST_CASE_METHOD(Flight, "ChangeAltitude_Should_FinishTheClimbWithoutStartingAHorizontalStep", "[battle][step]")
{
    const int elapsed = GENERATE(149, 150, 151, 160);
    CAPTURE(elapsed);
    REQUIRE(submit(*game, battle_order::ChangeAltitude{.change = board::elevationStep}));
    tick();
    REQUIRE(stepBattle(*game, elapsed, view));
    poll();
    CHECK(battle->activity.idle() == (elapsed >= 150));
    CHECK(shooter->movementPoints == 8);
    CHECK(sameTile(shooter->position, Position{10, 10}));
}

TEST_CASE_METHOD(Flight, "Move_Should_ClimbBeforeCrossingAnObstacleOnTheSecondStep", "[battle][step]")
{
    tile(10, 8).feature = 48;
    move(8);
    for (int i = 0; (i < 40) && (shooter->flightDelta == 0); i++)
    {
        tick();
    }
    REQUIRE(shooter->flightDelta != 0);
    CHECK(shooter->position.y == 9);
    CHECK(shooter->movementPoints == 7);
    finish();
    CHECK(shooter->position.y == 8);
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Flight, "DispatchActivity_Should_AbandonTheStep_If_TheDriveIsLostWhileClimbing", "[battle][step]")
{
    tile(10, 9).feature = 48;
    move();
    shooter->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    for (int i = 0; i < 48; i++)
    {
        tick();
    }
    poll();
    CHECK(battle->activity.idle());
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == 8);
}
