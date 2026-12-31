#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/line_of_sight.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <variant>

namespace
{

// The selected vehicle faces north with open ground ahead.
struct Orders : test_support::TwoUnits
{
    Orders()
    {
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 4;
        shooter->movementPoints = 8;
        timing->drive.front().front() = {.steps = {{{.ms = 10, .dy = -2}}}, .count = 1};
    }

    bool move(int x, int y)
    {
        const battle_order::Move order{
            .unitIndex = session->selected,
            .goal = {.x = x, .y = y},
            .inFormation = session->moveInFormation,
        };
        return submit(*game, order).has_value();
    }

    bool advance() { return move(10, 7); }
    void charge() { REQUIRE(submit(*game, battle_order::Charge{.target = 1})); }
    void poll() { REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue); }
    void tick()
    {
        StepView view;
        REQUIRE(stepBattle(*game, 10, view));
    }

    void driveTo(int row)
    {
        for (int i = 0; (i < 100) && (shooter->position.y != row); i++)
        {
            tick();
        }
        REQUIRE(shooter->position.y == row);
    }

    void stop()
    {
        for (int i = 0; (i < 100) && shooter->route.active; i++)
        {
            tick();
        }
        poll();
        REQUIRE(battle->activity.idle());
    }

    void undo() { REQUIRE(submit(*game, battle_order::Undo{})); }
};

} // namespace

TEST_CASE_METHOD(Orders, "Move_Should_PayForTheFirstStepImmediately", "[battle][orders]")
{
    REQUIRE(advance());
    CHECK(shooter->route.active);
    CHECK(shooter->movementPoints == 6);
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_AnotherActionIsRunning", "[battle][orders]")
{
    battle->activity.pause(100);
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_NoMovementPointsRemain", "[battle][orders]")
{
    shooter->movementPoints = 0;
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_DriveIsDestroyed", "[battle][orders]")
{
    shooter->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    CHECK_FALSE(advance());
    CHECK(shooter->movementPoints == 8);
    CHECK_FALSE(shooter->route.active);
}

TEST_CASE_METHOD(Orders, "StepBattle_Should_EndMove_If_DriveIsDestroyedOnTheWay", "[battle][orders]")
{
    REQUIRE(advance());
    driveTo(9);
    shooter->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    stop();
    CHECK(shooter->position.y == 9);
    CHECK(shooter->route.count == 0);
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Orders, "StepBattle_Should_ReachNextTile_If_VehicleWasRotated", "[battle][orders]")
{
    for (int facing = 0; facing < board::directions; facing++)
    {
        auto & drive = timing->drive.front().at(facing);
        drive.count = 1;
        drive.steps.front() = {.ms = 10, .dx = facing == 2 ? 2 : 0, .dy = facing == 0 ? -2 : 0};
    }

    REQUIRE(advance());
    shooter->position.facing = board::standing(2);
    driveTo(9);
    CHECK(shooter->position.x == 10);
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_UnitIsEntrenched", "[battle][orders]")
{
    shooter->entrenched = true;
    CHECK_FALSE(advance());
}

TEST_CASE_METHOD(Orders, "Move_Should_BeRefused_If_DestinationIsOffTheMap", "[battle][orders]")
{
    CHECK_FALSE(move(size, 7));
}

TEST_CASE_METHOD(Orders, "Move_Should_MoveOnlySelectedUnit", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 12, .y = 10});
    mate.movementPoints = 8;
    REQUIRE(advance());
    CHECK_FALSE(mate.route.active);
}

TEST_CASE_METHOD(Orders, "Move_Should_MoveWholeDetachment_If_MovingInFormation", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 12, .y = 10});
    Unit & stranger = add(type, 0, {.x = 14, .y = 10});
    mate.movementPoints = stranger.movementPoints = 8;
    stranger.detachment = 1;
    session->moveInFormation = true;
    REQUIRE(advance());
    CHECK(mate.route.active);
    CHECK(mate.route.goal.x == 12);
    CHECK(mate.route.goal.y == 7);
    CHECK_FALSE(stranger.route.active);
}

TEST_CASE_METHOD(Orders, "Move_Should_LeaveDestroyedUnitsBehindInFormation", "[battle][orders]")
{
    Unit & wreck = add(type, 0, {.x = 12, .y = 10});
    wreck.flags |= unit_flag::destroyed;
    wreck.route.goal = wreck.position;
    session->moveInFormation = true;
    REQUIRE(advance());
    stop();
    REQUIRE(shooter->position.y == 7);
    CHECK(sameTile(wreck.position, Position{12, 10}));
    CHECK(sameTile(wreck.route.goal, wreck.position));
}

TEST_CASE_METHOD(Orders, "Move_Should_UseTheDisplayedFacingAfterAnInterruptedRotation", "[battle][orders]")
{
    shooter->route.rotating = true;
    shooter->route.facing = 1;
    shooter->position.facing = board::standing(2);
    recordEvents();
    REQUIRE(advance());
    CHECK(std::ranges::contains(events, Event{battle_event::MoveOrdered{.facing = 1}}));
}

namespace
{

bool isWaiting(const Unit & unit)
{
    return (unit.flags & unit_flag::waiting) != 0U;
}

struct Queue : Orders
{
    Unit * ahead = &add(type, 0, {.x = 10, .y = 9});

    Queue()
    {
        ahead->movementPoints = 8;
        ahead->route.goal = ahead->position;
        shooter->route.goal = {.x = 10, .y = 7};
        shooter->route.count = 1;
        shooter->route.runs.front() = {.length = 3, .direction = 0};
    }

    void drive(int y) const
    {
        ahead->route.goal = {.x = 10, .y = y};
        ahead->route.resume = true;
        session->moveInFormation = true;
    }

    void resume()
    {
        battle->activity.move();
        shooter->route.resume = true;
        poll();
    }
};

} // namespace

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_Wait_If_UnitAheadIsUnderWay", "[battle][orders]")
{
    drive(6);
    resume();
    CHECK(isWaiting(*shooter));
    CHECK_FALSE(shooter->route.active);
    CHECK(shooter->route.count == 1);
    CHECK(shooter->movementPoints == 8);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_WaitForAnIndependentMoveOnlyUntilItReachesItsGoal", "[battle][orders]")
{
    const bool finishing = GENERATE(false, true);
    const bool arrived = GENERATE(false, true);
    CAPTURE(finishing, arrived);
    ahead->route.goal.y = arrived ? 9 : 8;
    ahead->route.independent = !finishing;
    ahead->route.finishing = finishing;
    ahead->route.active = true;
    resume();
    CHECK(isWaiting(*shooter) == !arrived);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_AbandonAResumedRouteWithoutMovement", "[battle][orders]")
{
    shooter->movementPoints = 0;
    resume();
    CHECK(battle->activity.idle());
    CHECK(sameTile(shooter->position, Position{10, 10}));
    CHECK(sameTile(shooter->route.goal, shooter->position));
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_Stop_If_TheBlockedRouteHasNoDetour", "[battle][orders]")
{
    for (int direction = 1; direction < board::directions; direction++)
    {
        const Position neighbour = board::adjacent(shooter->position, direction);
        Tile * tile = mapTile(session->map, neighbour.x, neighbour.y);
        REQUIRE(tile);
        tile->sealed = true;
    }
    resume();
    CHECK(battle->activity.idle());
    CHECK(shooter->movementPoints == 8);
    CHECK(sameTile(shooter->route.goal, shooter->position));
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_StopTheMovingUnitWhileItWaitsForItsNeighbour", "[battle][orders]")
{
    const bool squad = GENERATE(false, true);
    CAPTURE(squad);
    if (squad)
    {
        shooter->flags |= unit_flag::squad;
        type.flags = unit_type_flag::infantry;
    }
    drive(6);
    shooter->route.active = true;
    recordEvents();
    resume();
    REQUIRE(isWaiting(*shooter));
    CHECK(std::ranges::count(events, Event{battle_event::MotionStopped{.unitIndex = 0}}) == 1);
    CHECK(shooter->movementPoints == 8);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_MoveOn_If_WayIsClearAgain", "[battle][orders]")
{
    drive(6);
    resume();
    REQUIRE(isWaiting(*shooter));
    for (int i = 0; (i < 30) && (ahead->position.y == 9); i++)
    {
        tick();
    }
    REQUIRE(ahead->position.y == 8);
    poll();
    CHECK_FALSE(isWaiting(*shooter));
    CHECK(shooter->route.active);
    CHECK(shooter->route.next.y == 9);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_GoAround_If_NothingMovesUnitAheadOn", "[battle][orders]")
{
    drive(6);
    session->moveInFormation = false;
    resume();
    CHECK_FALSE(isWaiting(*shooter));
    CHECK(shooter->route.runs.front().direction != 0);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_GoAround_If_UnitAheadStandsStill", "[battle][orders]")
{
    resume();
    CHECK_FALSE(isWaiting(*shooter));
    CHECK(shooter->route.count != 0);
    CHECK(shooter->route.runs.front().direction != 0);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_NotWait_If_UnitAheadHasNoOrder", "[battle][orders]")
{
    session->moveInFormation = true;
    ahead->route.goal = {};
    resume();
    REQUIRE(shooter->route.active);
    CHECK_FALSE(isWaiting(*shooter));
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_NotWait_If_UnitAheadIsWaitingToo", "[battle][orders]")
{
    drive(6);
    ahead->flags |= unit_flag::waiting;
    resume();
    REQUIRE(shooter->route.active);
    CHECK_FALSE(isWaiting(*shooter));
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_LetUnitAheadFinishRotating_If_AnotherOneWaits", "[battle][orders]")
{
    drive(6);
    session->moveInFormation = true;
    battle->activity.move();
    ahead->route.rotating = true;
    ahead->route.facing = 2;
    resume();
    REQUIRE(isWaiting(*shooter));

    for (int i = 0; (i < 10) && !ahead->route.active; i++)
    {
        poll();
    }

    CHECK(ahead->route.active);
}

TEST_CASE_METHOD(Queue, "DispatchActivity_Should_LetEveryUnitRotate_If_DetachmentMovesInFormation", "[battle][orders]")
{
    session->moveInFormation = true;
    shooter->route = {};
    ahead->position.x = 12;
    REQUIRE(move(14, 10));
    REQUIRE(shooter->route.rotating);
    REQUIRE(ahead->route.rotating);

    for (int i = 0; i < 10; i++)
    {
        poll();
    }

    CHECK((ahead->flags & unit_flag::inTransit) != 0U);
    CHECK((shooter->flags & unit_flag::inTransit) != 0U);
}

TEST_CASE_METHOD(Queue, "Move_Should_LetRearUnitWait_If_DetachmentMovesInFormation", "[battle][orders]")
{
    session->moveInFormation = true;
    shooter->route = {};
    REQUIRE(advance());
    CHECK(isWaiting(*shooter));
    CHECK(shooter->undo.valid);
    CHECK(ahead->route.active);
}

TEST_CASE_METHOD(Queue, "StepBattle_Should_WaitAfterClosingTheGapToARotatingVehicle", "[battle][orders]")
{
    session->moveInFormation = true;
    shooter->route = {};
    ahead->position = {.x = 10, .y = 8, .facing = board::standing(4)};
    REQUIRE(advance());
    REQUIRE(ahead->route.rotating);
    driveTo(9);
    for (int i = 0; (i < 20) && !isWaiting(*shooter); i++)
    {
        tick();
    }
    REQUIRE(isWaiting(*shooter));
    CHECK(shooter->position.y == 9);
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Orders, "Undo_Should_RestorePositionAndMovement", "[battle][orders]")
{
    updateLinesOfSight(*session, *shooter);
    REQUIRE(advance());
    stop();
    REQUIRE(shooter->position.y == 7);
    undo();
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == 8);
    CHECK_FALSE(shooter->route.active);
}

TEST_CASE_METHOD(Orders, "Undo_Should_WorkOnlyOnce", "[battle][orders]")
{
    REQUIRE(advance());
    stop();
    undo();
    shooter->movementPoints = 3;
    CHECK(submit(*game, battle_order::Undo{}) == std::unexpected{Rejection::NothingToUndo});
    CHECK(shooter->movementPoints == 3);
}

TEST_CASE_METHOD(Orders, "Undo_Should_AnnounceTheTileVacatedByTheReturningVehicle", "[battle][orders]")
{
    updateLinesOfSight(*session, *shooter);
    REQUIRE(advance());
    stop();
    REQUIRE(shooter->position.y == 7);
    recordEvents();
    undo();
    CHECK(std::ranges::count(events, Event{battle_event::MoveUndone{.unitIndex = 0, .from = {10, 7}}}) == 1);
}

TEST_CASE_METHOD(Orders, "ChangeAltitude_Should_ClimbOneStep", "[battle][orders]")
{
    shooter->flags |= unit_flag::flyer;
    shooter->altitude = 2 * board::elevationStep;
    REQUIRE(submit(*game, battle_order::ChangeAltitude{.change = board::elevationStep}));
    CHECK(shooter->altitude == 3 * board::elevationStep);
}

TEST_CASE_METHOD(Orders, "ChangeAltitude_Should_LiftMarkerWithFlyer", "[battle][orders]")
{
    shooter->flags |= unit_flag::flyer;
    shooter->altitude = 2 * board::elevationStep;
    REQUIRE(submit(*game, battle_order::ChangeAltitude{.change = board::elevationStep}));
    CHECK(session->battleView->marker_dz == board::elevationStep);
}

TEST_CASE_METHOD(Orders, "Undo_Should_TakeBackEveryOrder_If_UnitMovedTwice", "[battle][orders]")
{
    updateLinesOfSight(*session, *shooter);
    REQUIRE(advance());
    stop();
    REQUIRE(shooter->position.y == 7);
    REQUIRE(move(10, 6));
    stop();
    REQUIRE(shooter->position.y == 6);
    undo();
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == 8);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnToTileWhereEnemyAppeared", "[battle][orders]")
{
    REQUIRE(advance());
    stop();
    REQUIRE(shooter->position.y == 7);
    undo();
    CHECK(shooter->position.y == 9);
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnToStart_If_EnemyWasInSightBefore", "[battle][orders]")
{
    updateLinesOfSight(*session, *shooter);
    REQUIRE(advance());
    stop();
    undo();
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_RestoreEntrenchment_If_ItMovedInFormation", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 12, .y = 10});
    mate.flags |= unit_flag::squad;
    mate.entrenched = true;
    mate.movementPoints = 8;
    session->moveInFormation = true;
    updateLinesOfSight(*session, *shooter);
    REQUIRE(advance());
    REQUIRE_FALSE(mate.entrenched);
    stop();
    undo();
    CHECK(mate.entrenched);
}

TEST_CASE_METHOD(Orders, "Undo_Should_TakeBackWholeFormation_If_FormationWasSwitchedOff", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 14, .y = 14});
    mate.movementPoints = 8;
    session->moveInFormation = true;
    updateLinesOfSight(*session, *shooter);
    REQUIRE(move(10, 6));
    REQUIRE(mate.undo.valid);
    stop();
    REQUIRE(shooter->position.y == 6);
    REQUIRE(mate.position.y == 10);
    session->moveInFormation = false;
    undo();
    CHECK(shooter->position.y == 10);
    CHECK(mate.position.y == 14);
}

TEST_CASE_METHOD(Orders, "Undo_Should_LeaveUnitInPlace_If_ItsOldTileIsTaken", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 14, .y = 14});
    const Unit & blocker = add(type, 0, {.x = 10, .y = 10});
    shooter->undo = shooter->undoPoint();
    mate.undo = mate.undoPoint();
    shooter->position.y = 6;
    mate.position.y = 8;
    undo();
    CHECK(shooter->position.y == 6);
    CHECK(mate.position.y == 14);
    CHECK(blocker.position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_SendOnlyOneBack_If_MateFoundEnemyOnOldTileOfSquadLeader", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 10, .y = 10});
    shooter->undo = shooter->undoPoint();
    mate.undo = mate.undoPoint();
    shooter->position.y = 6;
    mate.position.y = GENERATE(8, 10);
    undo();
    CHECK_FALSE(sameTile(shooter->position, mate.position));
}

TEST_CASE_METHOD(Orders, "Undo_Should_BringFlyerBack_If_UnitStandsBelow", "[battle][orders]")
{
    add(type, 0, {.x = 10, .y = 10});
    shooter->flags |= unit_flag::flyer;
    shooter->undo = shooter->undoPoint();
    shooter->position.y = 6;
    undo();
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnToGroundOccupiedOnlyByAWreckOrAFlyer", "[battle][orders]")
{
    const auto flags = GENERATE(unit_flag::destroyed, unit_flag::flyer);
    CAPTURE(flags);
    shooter->undo = shooter->undoPoint();
    shooter->position.y = 6;
    add(type, 0, {.x = 10, .y = 10}).flags |= flags;
    undo();
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Orders, "Undo_Should_LeaveOtherDetachmentsInPlace", "[battle][orders]")
{
    Unit & other = add(type, 0, {.x = 14, .y = 10});
    other.detachment = 1;
    other.undo = other.undoPoint();
    other.position.y = 8;
    shooter->undo = shooter->undoPoint();
    shooter->position.y = 6;
    undo();
    REQUIRE(shooter->position.y == 10);
    CHECK(other.position.y == 8);
}

TEST_CASE_METHOD(Orders, "Undo_Should_ReturnOnlyOneUnitToASharedDiscoveryTile", "[battle][orders]")
{
    Unit & first = add(type, 0, {.x = 14, .y = 10});
    Unit & second = add(type, 0, {.x = 14, .y = 10});
    shooter->undo = shooter->undoPoint();
    first.undo = first.undoPoint();
    second.undo = second.undoPoint();
    shooter->position.y = 6;
    first.position.y = 7;
    second.position.y = 8;
    undo();
    REQUIRE(shooter->position.y == 10);
    CHECK((first.position.y == 10) != (second.position.y == 10));
}

TEST_CASE_METHOD(Orders, "Undo_Should_RestoreAltitude", "[battle][orders]")
{
    shooter->flags |= unit_flag::flyer;
    shooter->altitude = 3 * board::elevationStep;
    shooter->undo = shooter->undoPoint();
    shooter->position.y = 6;
    shooter->altitude = board::elevationStep;
    undo();
    CHECK(shooter->position.y == 10);
    CHECK(shooter->altitude == 3 * board::elevationStep);
}

TEST_CASE_METHOD(Orders, "Undo_Should_RefreshHint", "[battle][orders]")
{
    REQUIRE(advance());
    stop();
    session->battleView->refresh_hint = false;
    undo();
    CHECK(session->battleView->refresh_hint);
}

TEST_CASE_METHOD(Orders, "ChangeAltitude_Should_BeRefused_If_FlyerWouldTouchGround", "[battle][orders]")
{
    shooter->flags |= unit_flag::flyer;
    shooter->altitude = board::elevationStep;
    CHECK_FALSE(submit(*game, battle_order::ChangeAltitude{.change = -board::elevationStep}));
}

TEST_CASE_METHOD(Orders, "ChangeAltitude_Should_BeRefused_If_UnitCannotFly", "[battle][orders]")
{
    CHECK_FALSE(submit(*game, battle_order::ChangeAltitude{.change = board::elevationStep}));
}

TEST_CASE_METHOD(Orders, "Charge_Should_KeepLastRoute", "[battle][orders]")
{
    shooter->route.runs.front() = Run{.length = 2, .direction = 1};
    charge();
    CHECK(shooter->route.runs.front().length == 2);
}

namespace
{

// The human leads army two and watches army one, which the computer plays.
struct WatchedMove : Orders
{
    WatchedMove()
    {
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.influence);
        session->zoom = 2;
        game->options.watch_ai = 1;
        session->currentPlayer = 0;
        session->viewer = 1;
        setOnlyHuman(*session, 1);
        shooter->flags |= 1U;
        // Nobody is left to spot the unit on the way.
        target->flags |= unit_flag::destroyed;
    }

    void infantry()
    {
        type.flags = unit_type_flag::infantry;
        shooter->flags |= unit_flag::squad;
        timing->walk.front() = {.steps = {{{.ms = 40, .dy = -2}}}, .count = 1};
        shooter->squadMemberDelays = {0, 5, 10, 25, 0};
    }

    void ambush()
    {
        target->flags = 2U;
        foe.flags = unit_type_flag::vehicle;
        foe.count = 1;
        foe.weapon.front() = &gun;
        foe.weaponsInSlot.front() = 1;
        foe.baseHitChance.front() = 80;
        target->shotsRemaining = target->snapFireShots = 1;
    }
};

} // namespace

TEST_CASE_METHOD(WatchedMove, "Move_Should_ArriveAtOnce_If_PlayerCannotSeeTheUnit", "[battle][orders]")
{
    REQUIRE(advance());
    CHECK(shooter->position.y == 7);
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_PauseAnUnseenFlyerAtTheObstacleUntilItHasClimbed", "[battle][orders]")
{
    type.flags = unit_type_flag::flyer;
    shooter->flags |= unit_flag::flyer;
    shooter->altitude = 32;
    timing->altitude.front().front() = {.ms = 10, .dy = -1};
    Tile * obstacle = mapTile(session->map, 10, 8);
    REQUIRE(obstacle);
    obstacle->feature = 48;
    REQUIRE(advance());
    for (int i = 1; i <= 48; i++)
    {
        tick();
        if ((i % 20 == 0) || (i == 48))
        {
            poll();
            CHECK(shooter->position.y == 9);
            CHECK(shooter->movementPoints == 7);
        }
    }
    tick();
    poll();
    CHECK(shooter->position.y == 7);
    CHECK(shooter->movementPoints == 5);
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_MoveStepByStep_If_PlayerSeesTheUnit", "[battle][orders]")
{
    shooter->flags |= 2U;
    REQUIRE(advance());
    CHECK(shooter->position.y > 7);
}

TEST_CASE_METHOD(WatchedMove, "DispatchActivity_Should_KeepTheLastVisiblePositionOnArrival", "[battle][orders]")
{
    shooter->flags |= 2U;
    target->flags = 2U;
    REQUIRE(move(10, 9));
    driveTo(9);
    recordEvents();
    stop();
    CHECK(std::ranges::none_of(events,
                               [](const Event & event) { return std::holds_alternative<battle_event::SquadSnapped>(event); }));
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_RefuseAnUnreachableComputerDestination", "[battle][orders]")
{
    const int column = GENERATE(-1, 10, 24);
    CAPTURE(column);
    for (int direction = 0; direction < board::directions; direction++)
    {
        const Position next = board::adjacent(shooter->position, direction);
        Tile * tile = mapTile(session->map, next.x, next.y);
        REQUIRE(tile);
        tile->sealed = true;
    }
    CHECK_FALSE(move(column, 7));
    CHECK(sameTile(shooter->position, Position{10, 10}));
    CHECK(shooter->movementPoints == 8);
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_LeaveAnUnseenUnitFacingAnUnaffordableFirstStep", "[battle][orders]")
{
    const bool squad = GENERATE(false, true);
    const int facing = GENERATE(0, 4);
    CAPTURE(squad, facing);
    if (squad)
    {
        infantry();
    }
    shooter->position.facing = board::standing(facing);
    shooter->movementPoints = 1;
    REQUIRE(advance());
    CHECK(shooter->position.y == 10);
    CHECK(shooter->position.facing == board::advancing);
    CHECK(shooter->movementPoints == 1);
    CHECK(shooter->route.rotating == (squad && facing != 0));
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_StopAnUnseenWideVehicleAtItsLastAffordableTile", "[battle][orders]")
{
    const int points = GENERATE(3, 4, 5);
    CAPTURE(points);
    type.flags |= unit_type_flag::wide;
    type.footprintByFacing.fill(0x10);
    type.combinedFootprint = 0x10;
    shooter->movementPoints = points;
    REQUIRE(advance());
    CHECK(shooter->position.y == (points < 4 ? 9 : 8));
    CHECK(shooter->movementPoints == (points == 4 ? 0 : 1));
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_AnimateTheArrivalHalfOfTheFirstStepSeenByAnEnemy", "[battle][orders]")
{
    const bool squad = GENERATE(false, true);
    CAPTURE(squad);
    if (squad)
    {
        infantry();
    }
    target->flags = 2U;
    recordEvents();
    REQUIRE(advance());
    REQUIRE(shooter->position.y == 9);
    CHECK(shooter->route.active);
    CHECK_FALSE(std::ranges::contains(events, Event{battle_event::ArrivedUnseen{.unitIndex = 0}}));
}

TEST_CASE_METHOD(WatchedMove, "Move_Should_AllowSnapFireBetweenSteps_If_WatchingIsOff", "[battle][orders]")
{
    game->options.watch_ai = 0;
    ambush();
    REQUIRE(advance());
    REQUIRE(battle->shotCount == 1);
    CHECK(battle->shots.front().source == 1);
    CHECK(shooter->position.y == 9);
    CHECK(shooter->movementPoints == 6);
    CHECK_FALSE(shooter->route.active);
}

TEST_CASE_METHOD(WatchedMove, "DispatchActivity_Should_WaitForRecoilBeforeStartingTheComputerRoute", "[battle][orders]")
{
    const int points = GENERATE(1, 2, 8);
    CAPTURE(points);
    shooter->movementPoints = points;
    shooter->recoil = 1;
    REQUIRE(advance());
    poll();
    CHECK(shooter->position.y == 10);
    CHECK(shooter->movementPoints == points);
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(WatchedMove, "DispatchActivity_Should_ResumeAfterRecoilOnlyWithMovementAndAWorkingDrive", "[battle][orders]")
{
    const int points = GENERATE(0, 6);
    const bool damaged = GENERATE(false, true);
    CAPTURE(points, damaged);
    shooter->recoil = 1;
    REQUIRE(advance());
    shooter->recoil = 0;
    shooter->movementPoints = points;
    if (damaged)
    {
        shooter->disabledWeaponSlotsAndDrive = drive_flag::destroyed;
    }
    poll();
    CHECK(shooter->position.y == ((points == 0 || damaged) ? 10 : 7));
    CHECK(sameTile(shooter->position, shooter->route.goal));
}

TEST_CASE_METHOD(WatchedMove, "StepBattle_Should_FinishTheRouteAtOnceAfterLosingSightOfTheMover", "[battle][orders]")
{
    shooter->flags |= 2U;
    REQUIRE(advance());
    REQUIRE(shooter->route.active);
    for (int i = 0; (i < 100) && (shooter->position.y == 10); i++)
    {
        tick();
    }
    CHECK(shooter->position.y == 7);
    CHECK(shooter->movementPoints == 2);
}

TEST_CASE_METHOD(WatchedMove, "StepBattle_Should_StopMovementSoundOnce_If_TheMoverFinishesOutOfSight", "[battle][orders]")
{
    const bool squad = GENERATE(false, true);
    CAPTURE(squad);
    if (squad)
    {
        infantry();
        type.voice = 2;
    }

    shooter->flags |= 2U;
    recordEvents();
    REQUIRE(advance());
    REQUIRE(std::ranges::contains(events, Event{battle_event::MotionStarted{.unitIndex = 0}}));
    driveTo(7);

    const auto arrival = std::ranges::find_last(events, Event{battle_event::ArrivedUnseen{.unitIndex = 0}});
    REQUIRE_FALSE(arrival.empty());
    const Event stopped = battle_event::MotionStopped{.unitIndex = 0};
    CHECK(std::ranges::count(events, stopped) == 1);
    CHECK(std::ranges::contains(arrival, stopped));
}

namespace
{

struct Charge : Orders
{
    static constexpr int south = 4;

    Charge()
    {
        add(foe, 1, {.x = 20, .y = 20});
        shooter->art = target->art = nullptr;
        shooter->position.facing = board::standing(south);
        shooter->target = 1;
        type.closeAssaultFactor = 20;
        timing->idle.fill({.ms = 100});
        timing->closeCombat.front().fill({.ms = {10}, .count = 1});
        timing->drive.front().at(south) = {.steps = {{{.ms = 10, .dy = 1}}}, .count = 1};
        timing->altitude.back().at(south) = {.ms = 10, .dy = 1};
        session->zoom = 2;
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        game->screen = Screen::Battle;
        battle->speed = 1;
        game->timers.schedule(battle->activityTimer, battle, 200, 0);
        game->timers.schedule(battle->animation, battle, 10, 0);
    }

    void run()
    {
        charge();

        for (uint32_t now = 10; now <= 5000; now += 10)
        {
            pollGame(game.get(), now);
        }
    }

    [[nodiscard]] bool isLost() const { return (target->flags & unit_flag::destroyed) != 0U; }

    void fly(int levels)
    {
        shooter->flags |= unit_flag::flyer;
        shooter->altitude = levels * board::elevationStep;
    }
};

} // namespace

TEST_CASE_METHOD(Charge, "Charge_Should_EndInCloseCombat_If_NoArtworkIsLoaded", "[battle][orders]")
{
    run();
    CHECK(isLost());
}

TEST_CASE_METHOD(Charge, "Charge_Should_LandForCloseCombat_If_UnitIsFlying", "[battle][orders]")
{
    fly(3);
    run();
    CHECK(shooter->altitude == board::elevationStep);
    CHECK(isLost());
}

TEST_CASE_METHOD(Charge, "Charge_Should_LandBesideTarget_If_UnitIsAlreadyThere", "[battle][orders]")
{
    fly(3);
    target->position = {.x = 10, .y = 11};
    run();
    CHECK(shooter->altitude == board::elevationStep);
    CHECK(isLost());
}

TEST_CASE_METHOD(Charge, "Charge_Should_FlyOntoTile_If_FlyingUnitBeatsSquad", "[battle][orders]")
{
    fly(GENERATE(1, 3));
    target->flags |= unit_flag::squad;
    run();
    CHECK(isLost());
    CHECK(sameTile(shooter->position, target->position));
    CHECK(battle->activity.idle());
}

TEST_CASE_METHOD(Charge, "Charge_Should_LoseFlyingUnit_If_SquadIsStronger", "[battle][orders]")
{
    const int duration = GENERATE(10, 500);
    CAPTURE(duration);
    timing->closeCombat.front().front() = {.ms = {duration}, .count = 1};
    fly(1);
    target->flags |= unit_flag::squad;
    type.closeAssaultFactor = 0;
    foe.closeAssaultFactor = 20;
    run();
    CHECK((shooter->flags & unit_flag::destroyed) != 0U);
    CHECK_FALSE(isLost());
    CHECK_FALSE(battle->activity.is(BattleActivity::CloseCombat));
}

TEST_CASE_METHOD(Charge, "Charge_Should_ArriveAtOnce_If_NobodyIsLeftToSeeTheUnit", "[battle][orders]")
{
    fly(1);
    target->flags |= unit_flag::squad;
    session->units.at(2).flags |= unit_flag::destroyed;
    shooter->flags |= 2U;
    session->viewer = 1;
    game->options.watch_ai = 1;
    charge();

    for (uint32_t now = 10; (now <= 5000) && !isLost(); now += 10)
    {
        pollGame(game.get(), now);
    }

    REQUIRE(isLost());
    CHECK_FALSE(shooter->route.active);
}

TEST_CASE_METHOD(Charge, "Charge_Should_StayBesideSquad_If_UnitIsOnTheGround", "[battle][orders]")
{
    target->flags |= unit_flag::squad;
    run();
    CHECK(isLost());
    CHECK_FALSE(sameTile(shooter->position, target->position));
}

TEST_CASE_METHOD(Charge, "Charge_Should_EndCharge_If_GroundIsTooHighToLand", "[battle][orders]")
{
    fly(4);
    target->position = {.x = 10, .y = 11};
    mapTile(session->map, 10, 10)->feature = 2U * board::elevationStep;
    run();
    CHECK(shooter->altitude == 4 * board::elevationStep);
    CHECK_FALSE(shooter->route.charging);
    CHECK_FALSE(isLost());
}

TEST_CASE_METHOD(Charge, "Charge_Should_FightAboveAnObstacleAtExactlyTheLandingHeight", "[battle][orders]")
{
    fly(3);
    target->position.y = 11;
    Tile * ground = mapTile(session->map, 10, 10);
    REQUIRE(ground);
    ground->feature = board::elevationStep;
    run();
    CHECK(shooter->altitude == 3 * board::elevationStep);
    CHECK(isLost());
}

TEST_CASE_METHOD(Charge, "Charge_Should_KeepTheFlyerBesideTheSquad_If_AnObstacleBlocksTheOverrun", "[battle][orders]")
{
    fly(1);
    target->position.y = 11;
    target->flags |= unit_flag::squad;
    Tile * ground = mapTile(session->map, 10, 11);
    REQUIRE(ground);
    ground->feature = 2 * board::elevationStep;
    run();
    REQUIRE(isLost());
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Charge, "Charge_Should_KeepTheFlyerBesideTheSquad_If_CloseCombatIsTied", "[battle][orders]")
{
    fly(1);
    game->random.counter = 0;
    type.closeAssaultFactor = 2;
    foe.flags = unit_type_flag::infantry;
    target->position.y = 11;
    target->flags |= unit_flag::squad;
    target->squadMemberDelays = {1, 1, 1, 0, 1};
    run();
    REQUIRE(shooter->engagements == 1);
    CHECK_FALSE(shooter->isDestroyed());
    CHECK_FALSE(isLost());
    CHECK(shooter->position.y == 10);
}

TEST_CASE_METHOD(Charge, "Charge_Should_StopAfterSpendingTheLastPointReachingTheSquad", "[battle][orders]")
{
    fly(1);
    type.flags = unit_type_flag::flyer;
    target->flags |= unit_flag::squad;
    shooter->movementPoints = 3;
    run();
    REQUIRE(isLost());
    CHECK(shooter->position.y == 13);
}

TEST_CASE_METHOD(Charge, "Charge_Should_ResolveUnwatchedSquadContactWithoutWaitingForAnotherOrder", "[battle][orders]")
{
    type.flags = unit_type_flag::infantry;
    shooter->flags |= unit_flag::squad;
    shooter->squadMemberDelays.fill(1);
    session->viewer = 1;
    game->options.watch_ai = 0;
    charge();
    poll();
    CHECK(shooter->position.y == 13);
    CHECK(battle->activity.is(BattleActivity::CloseCombat));
}

TEST_CASE_METHOD(Charge, "Charge_Should_StopAnUnwatchedVehicleNextToTheEnemyAfterSnappingItsFacing", "[battle][orders]")
{
    session->viewer = 1;
    game->options.watch_ai = 0;
    charge();
    poll();
    REQUIRE(shooter->position.y == 13);
    CHECK_FALSE(shooter->route.charging);
    CHECK_FALSE(isLost());
}

namespace
{

// A squad with a target too far away to reach this phase.
struct SquadMove : Orders
{
    uint32_t now{};

    SquadMove()
    {
        constexpr int south = 4;
        add(foe, 1, {.x = 20, .y = 20});
        type.flags = unit_type_flag::infantry;
        shooter->flags |= unit_flag::squad;
        shooter->position = {.x = 10, .y = 4, .facing = board::standing(south)};
        target->position.y = 20;
        timing->idle.fill({.ms = 100});

        constexpr std::array<int, board::directions> dx = {0, 2, 4, 2, 0, -2, -4, -2};
        constexpr std::array<int, board::directions> dy = {-2, -1, 0, 1, 2, 1, 0, -1};

        for (size_t direction = 0; direction < dx.size(); direction++)
        {
            timing->walk.at(direction) = {.steps = {{{.ms = 40, .dx = dx.at(direction), .dy = dy.at(direction)}}}, .count = 1};
        }

        shooter->squadMemberDelays = {0, 5, 10, 25, 0};
        session->zoom = 2;
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        game->screen = Screen::Battle;
        battle->speed = 1;
        game->timers.schedule(battle->activityTimer, battle, 200, 0);
        game->timers.schedule(battle->animation, battle, 10, 0);
    }

    [[nodiscard]] bool isWalking() const { return std::ranges::any_of(shooter->squadMembers, &SquadMember::walking); }

    // The activity ends while the squad leader still waits for the others halfway through the last step.
    void spendLastPoint()
    {
        REQUIRE(move(10, 8));

        while ((!battle->activity.idle() || !isWalking()) && (now < 20000))
        {
            now += 10;
            pollGame(game.get(), now);
        }

        REQUIRE(shooter->movementPoints == 0);
        REQUIRE(shooter->route.finishing);
        REQUIRE(isWalking());
    }

    bool finish()
    {
        for (const uint32_t end = now + 20000; now < end;)
        {
            now += 10;
            pollGame(game.get(), now);
        }

        return battle->activity.idle() && !shooter->route.active;
    }
};

} // namespace

TEST_CASE_METHOD(SquadMove, "Charge_Should_PayOncePerStep_If_SquadCharges", "[battle][orders]")
{
    shooter->movementPoints = 9;
    charge();
    CHECK(finish());
    CHECK(shooter->movementPoints == 1);
    CHECK(shooter->position.y == 8);
}

TEST_CASE_METHOD(SquadMove, "Charge_Should_EndCharge_If_LastMovementPointIsSpent", "[battle][orders]")
{
    charge();
    CHECK(finish());
    CHECK(shooter->movementPoints == 0);
    CHECK_FALSE(shooter->route.charging);
}

TEST_CASE_METHOD(SquadMove, "Charge_Should_EndCharge_If_TargetIsForgotten", "[battle][orders]")
{
    charge();

    while (!isWalking() && (now < 1000))
    {
        now += 10;
        pollGame(game.get(), now);
    }

    REQUIRE(isWalking());
    shooter->target = -1;
    CHECK(finish());
    CHECK_FALSE(shooter->route.charging);
    CHECK_FALSE(isWalking());
    CHECK(shooter->position.y == 5);
}

TEST_CASE_METHOD(SquadMove, "Move_Should_FinishMove_If_WalkingSquadMemberDies", "[battle][orders]")
{
    REQUIRE(advance());
    REQUIRE(shooter->squadMembers.at(1).walking);
    shooter->squadMemberDelays.at(1) = 0;
    CHECK(finish());
    CHECK(shooter->position.y == 7);
}

TEST_CASE_METHOD(SquadMove, "Move_Should_FinishMove_If_MateGotNewOrderDuringItsLastStep", "[battle][orders]")
{
    Unit & mate = add(type, 0, {.x = 13, .y = 4, .facing = shooter->position.facing});
    mate.flags |= unit_flag::squad;
    mate.squadMemberDelays = shooter->squadMemberDelays;
    mate.movementPoints = 9;
    spendLastPoint();
    charge();
    CHECK(finish());
    session->selected = session->unitIndex(mate);
    session->moveInFormation = true;
    REQUIRE(move(13, 6));
    CHECK(finish());
    CHECK(mate.position.y == 6);
    CHECK_FALSE(isWalking());
}

TEST_CASE_METHOD(SquadMove, "Undo_Should_StopSquadMembers_If_LastStepIsStillRunning", "[battle][orders]")
{
    spendLastPoint();
    REQUIRE(shooter->undo.valid);
    undo();
    CHECK(shooter->position.y == 4);
    CHECK_FALSE(isWalking());
    CHECK_FALSE(shooter->route.finishing);
}

TEST_CASE_METHOD(SquadMove, "Move_Should_PayOncePerStep_If_LastMoveWasInterrupted", "[battle][orders]")
{
    shooter->route.resume = true;
    REQUIRE(advance());
    CHECK(finish());
    CHECK(shooter->movementPoints == 2);
    CHECK(shooter->position.y == 7);
}

namespace
{

struct Entrench : Orders
{
    Entrench()
    {
        type.flags = unit_type_flag::infantry;
        type.count = 1;
        shooter->flags |= unit_flag::squad;
        timing->idleCount.fill(1);
        std::ranges::for_each(timing->entrenched, [](auto & steps) { steps.count = 1; });
    }
};

} // namespace

TEST_CASE_METHOD(Entrench, "Entrench_Should_SpendMovementAndShots", "[battle][orders]")
{
    REQUIRE(submit(*game, battle_order::Entrench{}));
    CHECK((shooter->entrenching && (shooter->movementPoints == 0) && (shooter->shotsRemaining == 0)));
}

TEST_CASE_METHOD(Entrench, "Entrench_Should_BeRefused_If_SquadHasMoved", "[battle][orders]")
{
    shooter->movementPoints = type.halfMovementRate - 1;
    CHECK(submit(*game, battle_order::Entrench{}) == std::unexpected{Rejection::TooTired});
}

TEST_CASE_METHOD(Entrench, "Entrench_Should_BeRefused_If_SquadIsEntrenchedAlready", "[battle][orders]")
{
    shooter->entrenched = true;
    CHECK(submit(*game, battle_order::Entrench{}) == std::unexpected{Rejection::Refused});
}

TEST_CASE_METHOD(Entrench, "Unentrench_Should_KeepMovementAndDice", "[battle][orders]")
{
    shooter->entrenched = true;
    const int movementPoints = shooter->movementPoints;
    const auto dice = game->random.state;
    shooter->squadMembersEntrenched = true;
    REQUIRE(submit(*game, battle_order::Unentrench{}));
    CHECK_FALSE(shooter->entrenched);
    CHECK_FALSE(shooter->squadMembersEntrenched);
    CHECK(shooter->movementPoints == movementPoints);
    CHECK(game->random.state == dice);
    CHECK_FALSE(submit(*game, battle_order::Unentrench{}));
}

TEST_CASE_METHOD(Entrench, "Entrench_Should_BeRefused_If_BattleIsInCity", "[battle][orders]")
{
    session->map.city = true;
    CHECK(submit(*game, battle_order::Entrench{}) == std::unexpected{Rejection::WrongGround});
}

TEST_CASE_METHOD(Entrench, "Entrench_Should_BlameGroundFirst_If_SquadHasMovedToo", "[battle][orders]")
{
    shooter->movementPoints = 0;
    session->map.city = true;
    CHECK(submit(*game, battle_order::Entrench{}) == std::unexpected{Rejection::WrongGround});
}

namespace
{

// A squad has used up its movement on the way to the north. Its squad leader is walking north-east.
struct LastStep : Orders
{
    static constexpr Position planned{.x = 10, .y = 9};
    Position turned = board::adjacent(shooter->position, 1);

    LastStep()
    {
        shooter->flags |= unit_flag::squad | unit_flag::inTransit;
        shooter->movementPoints = 0;
        battle->finishingStep = true;
        shooter->squadMembers.at(board::squadLeader).action = board::withFacing(board::advancing, 1);
        shooter->route = Route{.goal = shooter->position, .next = planned, .active = true, .finishing = true};
    }
};

} // namespace

TEST_CASE_METHOD(LastStep, "StepBattle_Should_FollowSquadLeader_If_MoveHasEnded", "[battle][orders]")
{
    tick();
    CHECK(sameTile(shooter->position, turned));
}

TEST_CASE_METHOD(LastStep, "StepBattle_Should_ReleaseTheReservation_If_TheSquadLeaderStaysOnCourse", "[battle][orders]")
{
    shooter->squadMembers.at(board::squadLeader).action = board::advancing;
    tick();
    REQUIRE(sameTile(shooter->position, planned));
    const Tile * destination = mapTile(session->map, planned.x, planned.y);
    REQUIRE(destination);
    CHECK_FALSE(destination->reserved);
}

TEST_CASE_METHOD(LastStep, "StepBattle_Should_KeepPlannedTile_If_AnotherUnitStandsInTheWay", "[battle][orders]")
{
    add(type, 0, turned);
    tick();
    CHECK(sameTile(shooter->position, planned));
}

TEST_CASE_METHOD(LastStep, "StepBattle_Should_KeepTheSquadOnTheMap_If_TheSquadLeaderRotatesAcrossTheEdge", "[battle][orders]")
{
    session->zoom = 2;
    shooter->position.x = 23;
    shooter->route.next.x = 23;
    shooter->route.goal = shooter->position;
    tick();
    CHECK(sameTile(shooter->position, Position{23, 10}));
}
