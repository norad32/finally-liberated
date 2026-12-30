#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_feedback.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>

using test_support::BattleFeedback;

TEST_CASE_METHOD(BattleFeedback, "MoveRoutedUnits_Should_RequestShutdownOnce_If_MotionEnds", "[battle][feedback]")
{
    auto & unit = game->session.units.front();
    unit.position = {.x = 20, .y = 20};
    motionSound(game.get(), &unit);
    samples.clear();
    game->session.battle->activity.moveRoutedUnits();
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    game->session.battle->activity.moveRoutedUnits();
    dispatchActivity(*game);
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "fade_figure:1", .key = 1015, .volume = 39, .pan = 64});
}

TEST_CASE_METHOD(BattleFeedback, "MoveRoutedUnits_Should_DeferShutdown_If_SquadMemberIsWalking", "[battle][feedback]")
{
    auto & unit = game->session.units.front();
    unit.squadMemberDelays.front() = 1;
    unit.squadMembers.front().walking = true;
    motionSound(game.get(), &unit);
    samples.clear();
    game->session.battle->activity.moveRoutedUnits();
    dispatchActivity(*game);
    CHECK(samples.empty());
}

namespace
{

struct Rout : test_support::TwoUnits
{
    Rout()
    {
        session->scenario = 0x1300;
        session->map.width = 70;
        session->map.height = 78;
        constexpr size_t tiles = size_t{70} * 78;
        session->map.tiles.allocate(tiles);
        session->search.routeCosts.allocate(tiles);
        session->search.influence.allocate(tiles);
        REQUIRE(session->map.tiles);
        REQUIRE(session->search.routeCosts);
        REQUIRE(session->search.influence);
        type.flags = unit_type_flag::vehicle;
        type.halfMovementRate = 4;
        shooter->position = {.x = 30, .y = 30};
        shooter->flags = unit_flag::routed;
        battle->activity.moveRoutedUnits();
        recordEvents();
    }

    void markExit(int x, int y) const
    {
        Tile * tile = mapTile(session->map, x, y);
        REQUIRE(tile);
        *tile = {.terrain = board::impassableTerrain, .feature = 0xf0};
    }

    void startMove()
    {
        battle->noSelection = true;
        shooter->flags |= unit_flag::routMovePending;
        REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    }

    void finishStep()
    {
        StepView view;
        for (int i = 0; (i < 40) && shooter->route.active; i++)
        {
            REQUIRE(stepBattle(*game, 10, view));
        }
        REQUIRE_FALSE(shooter->route.active);
    }

    [[nodiscard]] bool hasRouteTo(int x, int y) const
    {
        return std::ranges::contains(
            events, Event{battle_event::RouteTraced{.site = "withdraw_actors:1", .unitIndex = 0, .x = x, .y = y}});
    }
};

} // namespace

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_OnlyRemoveRoutedUnitsBesideExitsNearTheBorder", "[battle][rout]")
{
    struct Example
    {
        int x;
        int y;
        bool leaves;
    };
    const auto point = GENERATE(Example{2, 30, true},
                                Example{3, 30, false},
                                Example{66, 30, false},
                                Example{67, 30, true},
                                Example{30, 6, true},
                                Example{30, 7, false},
                                Example{30, 66, false},
                                Example{30, 67, true});
    CAPTURE(point.x, point.y);
    shooter->position = {.x = point.x, .y = point.y};
    markExit(point.x, point.y - 1);
    dispatchActivity(*game);
    CHECK(shooter->isDestroyed() == point.leaves);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_KeepARoutedUnitAtTheEdgeWithoutAnExit", "[battle][rout]")
{
    shooter->position = {.x = 0, .y = 0};
    dispatchActivity(*game);
    CHECK(shooter->isActive());
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_LeaveNoWreck_If_ARoutedVehicleLeaves", "[battle][rout]")
{
    shooter->position = {.x = 30, .y = 1};
    markExit(30, 0);
    dispatchActivity(*game);
    REQUIRE(shooter->isDestroyed());
    CHECK(battle->lossCount == 0);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_SendRoutedUnitsTowardsTheirOwnDeploymentEdge", "[battle][rout]")
{
    struct Example
    {
        int scenario;
        int x;
        int y;
    };
    const auto edge =
        GENERATE(Example{0x1100, 68, 30}, Example{0x1200, 1, 30}, Example{0x1300, 30, 1}, Example{0x1400, 30, 68});
    CAPTURE(edge.scenario);
    session->scenario = edge.scenario;
    markExit(30, 69);
    startMove();
    CHECK(hasRouteTo(edge.x, edge.y));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_TryAnotherRow_If_TheEasternEdgeIsBlocked", "[battle][rout]")
{
    session->scenario = 0x1100;
    markExit(68, 30);
    game->random.counter = 0;
    startMove();
    CHECK(hasRouteTo(68, 27));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_ShiftTheDestinationAfterSixBlockedRoutes", "[battle][rout]")
{
    for (int x = 30; x <= 45; x += 3)
    {
        Tile * tile = mapTile(session->map, x, 1);
        REQUIRE(tile);
        tile->terrain = board::impassableTerrain;
    }
    game->random.counter = 3;
    startMove();
    CHECK(hasRouteTo(48, 1));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_StopTheRoutedUnit_If_EveryExitRouteIsCutOff", "[battle][rout]")
{
    std::ranges::fill(session->map.tiles.view(), Tile{.sealed = true});
    Tile * start = mapTile(session->map, 30, 30);
    REQUIRE(start);
    start->sealed = false;
    startMove();
    CHECK(std::ranges::contains(events, Event{battle_event::MotionStopped{.unitIndex = 0}}));
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    CHECK(shooter->isActive());
    CHECK(sameTile(shooter->position, Position{30, 30}));
    CHECK(shooter->movementPoints == 0);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_AnimateTheRoutedUnit_If_ComputerMovesAreHidden", "[battle][rout]")
{
    session->viewer = 1;
    game->options.watch_ai = 0;
    startMove();
    CHECK(std::ranges::contains(events, Event{battle_event::MotionStarted{.unitIndex = 0}}));
    CHECK(sameTile(shooter->position, Position{30, 30}));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_StartOnlyOneRoutedUnitAtATime", "[battle][rout]")
{
    target->flags = unit_flag::routed | unit_flag::routMovePending;
    startMove();
    CHECK((shooter->flags & unit_flag::routMovePending) == 0U);
    CHECK((target->flags & unit_flag::routMovePending) != 0U);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_HandOverAfterSkippingInactiveRoutedUnits", "[battle][rout]")
{
    shooter->flags |= GENERATE(unit_flag::destroyed, unit_flag::embarked);
    CAPTURE(shooter->flags);
    startMove();
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_WaitForTheActiveRoutBeforeHandingOver", "[battle][rout]")
{
    shooter->route.active = true;
    shooter->movementPoints = GENERATE(0, 1);
    CAPTURE(shooter->movementPoints);
    dispatchActivity(*game);
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_KeepRotatingTowardsTheExitBeforeStartingTheRout", "[battle][rout]")
{
    shooter->position.facing = board::standing(4);
    startMove();
    REQUIRE(shooter->route.rotating);
    StepView view;
    REQUIRE(stepBattle(*game, 10, view));
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
    CHECK(shooter->position.y == 30);
    CHECK(shooter->movementPoints == 8);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_CompleteTheFirstHalfOfARoutAfterMovementPointsRunOut", "[battle][rout]")
{
    shooter->route.active = true;
    shooter->squadMembers.at(board::squadLeader).wait = 1;
    dispatchActivity(*game);
    REQUIRE(battle->activity.is(BattleActivity::Handover));
    CHECK(shooter->route.finishing);
}

TEST_CASE_METHOD(Rout, "StepBattle_Should_FinishTheRoutedSquadsLastStepAfterHandover", "[battle][rout]")
{
    session->zoom = 2;
    type.flags = unit_type_flag::infantry;
    shooter->flags |= unit_flag::inTransit | unit_flag::squad;
    shooter->position.facing = board::advancing;
    shooter->route.next = {.x = 30, .y = 29, .facing = board::advancing};
    shooter->route.active = true;
    shooter->squadMemberDelays.back() = 1;
    shooter->squadMembers.back() = {.x = 944, .y = 960, .action = board::advancing, .wait = 1};
    timing->idleCount.fill(1);
    timing->idle.fill({.ms = 100});
    timing->walk.front() = {.steps = {{{.ms = 10, .dy = -2}}}, .count = 1};
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    REQUIRE(battle->activity.is(BattleActivity::Handover));
    finishStep();
    CHECK(sameTile(shooter->position, Position{30, 29}));
    CHECK((shooter->flags & unit_flag::routed) != 0U);
}

TEST_CASE_METHOD(Rout, "DispatchActivity_Should_StopTheRoutedUnitAfterTheMidpoint", "[battle][rout]")
{
    shooter->route.active = true;
    shooter->secondHalf = 1;
    shooter->squadMembers.at(board::squadLeader).wait = 1;
    dispatchActivity(*game);
    REQUIRE(battle->activity.is(BattleActivity::Handover));
    CHECK_FALSE(shooter->route.active);
}
