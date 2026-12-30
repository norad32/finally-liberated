#include "fl/battle/board.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Animation : test_support::TwoUnits
{
    BattleView * view = session->battleView.get();
    uint32_t now{};

    Animation()
    {
        game->screen = Screen::Battle;
        battle->speed = 1;
        game->timers.schedule(battle->animation, battle, 10, 0);
    }

    void tick()
    {
        now += 10;
        pollGame(game.get(), now);
    }
};

} // namespace

TEST_CASE_METHOD(Animation, "PollGame_Should_WaitForTheFirstPaintBeforeAdvancingTheMarker", "[battle][animation]")
{
    battle->markerTime = 0;
    tick();
    REQUIRE(battle->markerTime == 0);
    tick();
    CHECK(battle->markerTime == 10);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_StopTheMarkerAtTheEndOfItsEntry", "[battle][animation]")
{
    session->painted = true;
    battle->markerTime = 440;
    tick();
    REQUIRE(battle->markerTime == 450);
    tick();
    CHECK(battle->markerTime == 450);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_StartADepartingMarkerWithoutSpendingTheFirstTick", "[battle][animation]")
{
    session->departures_count = 1;
    auto & marker = session->departures.front();
    marker.age = -1;
    tick();
    REQUIRE(marker.age == 0);
    tick();
    CHECK(marker.age == 10);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_EndTargetHighlightAfterTheLastFrame", "[battle][animation]")
{
    view->target_cycles = 1;
    view->target_marker.fill({.duration = 10});
    tick();
    REQUIRE(view->target_frame == 0);
    for (int i = 0; i < 4; ++i)
    {
        tick();
    }
    REQUIRE(view->target_frame == 4);
    tick();
    CHECK(view->target_cycles == 0);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_RepeatTheTargetMarkerWhileCyclesRemain", "[battle][animation]")
{
    view->target_cycles = 2;
    view->target_marker.fill({.duration = 10});
    view->target_frame = 4;
    view->target_delay = 10;
    tick();
    CHECK(view->target_frame == 0);
    CHECK(view->target_cycles == 1);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_AlternateDeflectorShieldFramesAtTheirOwnDurations", "[battle][animation]")
{
    battle->deflectorShields = true;
    view->deflectorShield.front().duration = 10;
    view->deflectorShield.back().duration = 20;
    tick();
    REQUIRE(view->deflectorShieldFrame == 0);
    tick();
    REQUIRE(view->deflectorShieldFrame == 1);
    tick();
    CHECK(view->deflectorShieldFrame == 1);
    tick();
    CHECK(view->deflectorShieldFrame == 0);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_CarryExcessTimeIntoTheNextSceneryFrame", "[battle][animation]")
{
    auto & area = view->areas.emplace_back();
    area.count = 2;
    area.poses.front().duration = 6;
    area.poses.at(1).duration = 15;
    tick();
    tick();
    REQUIRE(area.frame == 1);
    CHECK(area.delay == 11);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_UseHalfAsManyFramesForAnOwnedObjective", "[battle][animation]")
{
    const int owner = GENERATE(-1, 0, 1);
    CAPTURE(owner);
    session->regions.front().objectiveCount = 1;
    session->objectiveOwner.front() = owner;
    view->objective.at(owner + 1).fill({.duration = 10});
    tick();
    for (int i = 0; i < 10; ++i)
    {
        tick();
    }
    CHECK(view->objective_frame.front() == (owner == -1 ? 10 : 0));
}

TEST_CASE_METHOD(Animation, "PollGame_Should_MoveARecalledFlyerTowardsItsOwnEdge", "[battle][animation]")
{
    const int facing = GENERATE(2, 6);
    CAPTURE(facing);
    shooter->flags = unit_flag::flyer | unit_flag::strikeCraft | unit_flag::destroyed;
    shooter->recallFrame = board::standing(facing);
    auto & steps = timing->drive.front().at(facing);
    steps.count = 1;
    steps.steps.front().ms = 10;
    auto & flight = session->viewOf(*shooter).returning;
    flight = {.x = 80, .distance = 8, .remaining = 8, .delay = 10};
    tick();
    REQUIRE(flight.remaining == 4);
    tick();
    CHECK(flight.x == (facing == 2 ? 88 : 72));
    CHECK(flight.remaining == 0);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_UseProjectedSpansAtHalfZoom", "[battle][animation]")
{
    const int zoom = GENERATE(4, 8);
    CAPTURE(zoom);
    session->zoom = zoom;
    view->projected_spans = zoom != 4;
    view->zoom_changed = true;
    tick();
    CHECK(view->projected_spans == (zoom == 4));
}

TEST_CASE_METHOD(Animation, "PollGame_Should_AdvanceIdleSquadMembersAtDifferentTimes", "[battle][animation]")
{
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays = {1, 11, 0, 0, 1};
    timing->idleCount.front() = 2;
    timing->idle.front().ms = 9;
    timing->idle.at(1).ms = 9;
    tick();
    tick();
    const auto & frames = session->viewOf(*shooter).poseFrame;
    CHECK(frames.front() == 1);
    CHECK(frames.at(1) == 0);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_RestartTheIdlePoseWhenSquadRecoilExpires", "[battle][animation]")
{
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays.back() = 1;
    timing->idleCount.front() = 2;
    timing->idle.front().ms = 9;
    timing->idle.at(1).ms = 9;
    auto & pose = session->viewOf(*shooter);
    pose.poseDelay.back() = -20;
    pose.poseFrame.back() = 1;
    tick();
    REQUIRE(pose.poseDelay.back() == -10);
    tick();
    CHECK(pose.poseFrame.back() == 0);
    CHECK(pose.poseDelay.back() == 10);
}

TEST_CASE_METHOD(test_support::TwoUnits, "PollGame_Should_StartRecoilWithoutSpendingTime", "[battle][animation]")
{
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    shooter->recoil = 0x20;
    shooter->recoilTime = 500;
    shooter->recoilPending = true;
    pollGame(game.get(), 10);
    CHECK(shooter->recoilTime == 500);
    pollGame(game.get(), 20);
    CHECK(shooter->recoilTime < 500);
}

TEST_CASE_METHOD(test_support::TwoUnits, "PollGame_Should_CloseBattle_If_LastUnitDiesDuringReview", "[battle][animation]")
{
    game->root = FL_TEST_DIRECTORY;
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    session->armyCount = 2;
    session->currentPlayer = session->viewer = 1;
    session->review = 1;
    session->selected = 1;
    target->detached = true;
    target->flags |= unit_flag::destroyed;
    battle->activity.finishUnit(1);
    pollGame(game.get(), 100);
    CHECK(session->battle == nullptr);
}
