#include "fl/battle/board.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/render/sprites.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/two_units.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>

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

struct Deployment : test_support::TwoUnits
{
    DeploymentArt sheet{};
    UnitView * pose = &session->viewOf(*shooter);

    Deployment()
    {
        game->screen = Screen::Deploy;
        game->timers.schedule(session->deploy_timer, session, 10, 0);
        shooter->sheet = &sheet;
        auto & idle = sheet.squadLeader.idle.front();
        idle.front() = {.count = 1, .duration = 10};
        idle.at(1) = {.count = 1, .duration = 20};
    }
};

} // namespace

TEST_CASE_METHOD(Deployment, "PollGame_Should_AnimateOnlyTheViewersDeployedModels", "[battle][animation]")
{
    target->sheet = &sheet;
    const Unit & reserve = add(type, 0, {.x = 6, .y = 6});
    pollGame(game.get(), 10);
    pollGame(game.get(), 20);
    REQUIRE(pose->poseFrame.back() == 1);
    CHECK(session->viewOf(*target).poseDelay.back() == 0);
    CHECK(session->viewOf(reserve).poseDelay.back() == 0);
}

TEST_CASE_METHOD(Deployment, "PollGame_Should_RestartTheDeploymentPoseAtTheFirstEmptyFrame", "[battle][animation]")
{
    pollGame(game.get(), 10);
    pollGame(game.get(), 39);
    REQUIRE(pose->poseFrame.back() == 1);
    pollGame(game.get(), 49);
    CHECK(pose->poseFrame.back() == 0);
    CHECK(pose->poseDelay.back() == 1);
}

TEST_CASE_METHOD(Deployment, "PollGame_Should_WrapAFullSequenceOfDeploymentPoses", "[battle][animation]")
{
    sheet.squadLeader.idle.front().fill({.count = 1, .duration = 10});
    pollGame(game.get(), 10);
    pollGame(game.get(), 80);
    REQUIRE(pose->poseFrame.back() == 7);
    pollGame(game.get(), 90);
    CHECK(pose->poseFrame.back() == 0);
}

TEST_CASE_METHOD(Deployment, "PollGame_Should_LimitDeploymentCatchUpToOneSecond", "[battle][animation]")
{
    const uint32_t elapsed = GENERATE(999U, 1000U, 1001U, 5000U);
    CAPTURE(elapsed);
    sheet.squadLeader.idle.front().front().duration = 1010;
    pollGame(game.get(), 10);
    pollGame(game.get(), 10 + elapsed);
    CHECK(pose->poseDelay.back() == (elapsed == 999 ? 11 : 10));
}

TEST_CASE_METHOD(Deployment, "PollGame_Should_FreezeDeploymentPoses_If_TheClockMovesBackwards", "[battle][animation]")
{
    pollGame(game.get(), 50);
    REQUIRE(pose->poseDelay.back() == 10);
    pollGame(game.get(), 20);
    CHECK(pose->poseDelay.back() == 10);
}

TEST_CASE_METHOD(Deployment, "PollGame_Should_UseSeparateEntrenchedPosesForDeployedSquadMembers", "[battle][animation]")
{
    type.flags = unit_type_flag::infantry;
    shooter->entrenched = true;
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays = {1, 2, 3, 4, 5};
    sheet.squadMembers = std::make_unique<DeploymentPoses>();
    sheet.squadLeader.entrenched.front().front() = {.count = 1, .duration = 15};
    sheet.squadMembers->entrenched.front().front() = {.count = 1, .duration = 30};
    pollGame(game.get(), 10);
    CHECK(pose->poseDelay == std::array{31, 32, 33, 34, 20});
}

TEST_CASE_METHOD(Animation, "PollGame_Should_RestartAnOutOfRangePoseOnEntrenching", "[battle][animation]")
{
    shooter->flags = unit_flag::squad;
    shooter->entrenching = true;
    shooter->squadMemberDelays.back() = 1;
    timing->entrenchAnimation = {.ms = {9, 19}, .count = 2};
    auto & pose = session->viewOf(*shooter);
    pose.poseFrame.back() = 2;
    pose.nextPose.back() = true;
    tick();
    REQUIRE(pose.poseFrame.back() == 0);
    tick();
    CHECK(pose.poseFrame.back() == 1);
    CHECK(pose.poseDelay.back() == 20);
}

TEST_CASE_METHOD(Animation,
                 "PollGame_Should_SwitchTheSquadLeaderAndOtherSquadMembersToEntrenchedPosesIndependently",
                 "[battle][animation]")
{
    const bool squadLeaderEntrenched = GENERATE(false, true);
    CAPTURE(squadLeaderEntrenched);
    shooter->flags = unit_flag::squad;
    shooter->entrenched = squadLeaderEntrenched;
    shooter->squadMembersEntrenched = !squadLeaderEntrenched;
    shooter->squadMemberDelays.fill(1);
    timing->idleCount.front() = 1;
    timing->idle.front().ms = 29;
    timing->entrenched.front() = {.ms = {9, 19}, .count = 2};
    tick();
    tick();
    const auto & frames = session->viewOf(*shooter).poseFrame;
    CHECK(frames.front() == (squadLeaderEntrenched ? 0 : 1));
    CHECK(frames.back() == (squadLeaderEntrenched ? 1 : 0));
}

TEST_CASE_METHOD(Animation, "PollGame_Should_SkipTheFirstIdleFrame_If_TheNextPoseIsDue", "[battle][animation]")
{
    const int frames = GENERATE(1, 2);
    CAPTURE(frames);
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays.back() = 1;
    timing->idleCount.front() = frames;
    timing->idle.front().ms = 10;
    timing->idle.at(1).ms = 20;
    auto & pose = session->viewOf(*shooter);
    pose.nextPose.back() = true;
    tick();
    CHECK(pose.poseFrame.back() == (frames == 1 ? 0 : 1));
    CHECK(pose.poseDelay.back() == (frames == 1 ? 11 : 21));
}

TEST_CASE_METHOD(Animation, "PollGame_Should_LeaveUnitsInTransferOutOfTheIdleAnimation", "[battle][animation]")
{
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays.back() = 1;
    shooter->transferAction = board::standing(4);
    shooter->squadMembers.back() = {.action = shooter->transferAction, .delay = 20, .walking = true};
    timing->idleCount.front() = 2;
    timing->idle.front().ms = 10;
    timing->idle.at(1).ms = 20;
    tick();
    REQUIRE(shooter->squadMembers.back().walking);
    CHECK(session->viewOf(*shooter).poseDelay.back() == 0);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_MarkOnlyChangedPosesWhileThePickerIsOpen", "[battle][animation]")
{
    game->picker.owners.allocate(1);
    REQUIRE(game->picker.owners);
    timing->idleCount.front() = 2;
    timing->idle.front().ms = 10;
    timing->idle.at(1).ms = 20;
    target->position.facing = board::standing(2);
    tick();
    REQUIRE_FALSE(game->picker.changed.front());
    tick();
    CHECK(game->picker.changed.front());
    CHECK_FALSE(game->picker.changed.at(1));
}

TEST_CASE_METHOD(Animation, "PollGame_Should_ReportTicksRelativeToTheInitialCounterAtBattleSpeed", "[battle][animation]")
{
    static uint32_t time;
    static int duration;
    time = 0;
    duration = 0;
    game->initial_counter = 4;
    game->observeTick = [](uint32_t tickTime, int elapsed)
    {
        time = tickTime;
        duration = elapsed;
    };
    battle->speed = 3;
    tick();
    CHECK(time == 6);
    CHECK(duration == 20);
}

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

TEST_CASE_METHOD(Animation, "PollGame_Should_LeaveTheMarkerInPlace_If_HalfSpeedRoundsTheTickToZero", "[battle][animation]")
{
    battle->speed = 0;
    session->painted = true;
    battle->markerTime = 10;
    game->timers.schedule(battle->animation, battle, 1, 0);
    pollGame(game.get(), 1);
    CHECK(battle->markerTime == 10);
}

TEST_CASE_METHOD(Animation, "PollGame_Should_AttachTheMarkerOnlyToAChargingVehicle", "[battle][animation]")
{
    const auto flags = GENERATE(0U, unit_flag::flyer, unit_flag::squad);
    const bool turning = GENERATE(false, true);
    CAPTURE(flags, turning);
    shooter->flags = flags;
    shooter->route.active = shooter->route.charging = true;
    shooter->route.rotating = turning;
    session->painted = true;
    battle->markerTime = 440;
    view->charge_origin = shooter->position;
    shooter->squadMembers.back().x = 315;
    tick();
    REQUIRE(battle->markerTime == 450);
    CHECK(view->marker_dx == ((flags == 0U && !turning) ? 5 : 0));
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
    for (int i = 0; i < 4; i++)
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
    for (int i = 0; i < 10; i++)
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

TEST_CASE_METHOD(Animation, "PollGame_Should_RestartTheIdlePose_If_SquadRecoilExpires", "[battle][animation]")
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
