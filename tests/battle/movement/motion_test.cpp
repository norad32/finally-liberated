#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/pose.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <memory>

namespace
{

struct Squad : test_support::TwoUnits
{
    StepView view;

    Squad()
    {
        session->search.routeCosts.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        type.flags = unit_type_flag::infantry;
        type.halfMovementRate = 4;
        shooter->flags |= unit_flag::squad;
        shooter->movementPoints = 8;
        shooter->position.facing = board::standing(0);
        shooter->squadMemberDelays.fill(1);
        timing->idle.fill({.ms = 100});
        constexpr std::array<int, 8> dx{0, 2, 4, 2, 0, -2, -4, -2};
        constexpr std::array<int, 8> dy{-2, -1, 0, 1, 2, 1, 0, -1};
        for (size_t i = 0; i < dx.size(); i++)
        {
            const MotionStep step{.ms = 9, .dx = dx.at(i), .dy = dy.at(i)};
            timing->walk.at(i) = {.steps = {step, step}, .count = 2};
        }
        recordEvents();
    }

    void move(int x, int y) { REQUIRE(submit(*game, battle_order::Move{.goal = {.x = x, .y = y}})); }

    void poll() { REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue); }

    void walkUntil(const auto & reached)
    {
        for (int i = 0; (i < 100) && !reached(); i++)
        {
            REQUIRE(stepBattle(*game, 10, view));
        }
        REQUIRE(reached());
    }

    void approachEnemy(bool charging)
    {
        if (charging)
        {
            REQUIRE(submit(*game, battle_order::Charge{.target = 1}));
            poll();
        }
        else
        {
            move(10, 7);
        }
    }

    void finish()
    {
        for (int i = 0; (i < 400) && !battle->activity.idle(); i++)
        {
            REQUIRE(stepBattle(*game, 10, view));
            if (i % 20 == 19)
            {
                poll();
            }
        }
        REQUIRE(battle->activity.idle());
    }

    Tile & tile(int x, int y)
    {
        Tile * result = mapTile(session->map, x, y);
        REQUIRE(result);
        return *result;
    }
};

} // namespace

TEST_CASE_METHOD(test_support::TwoUnits, "RotateSelected_Should_RotateInPlace", "[battle][motion]")
{
    rotateSelected(*session, 3);
    CHECK(board::facing(shooter->position.facing) == 3);
    CHECK(shooter->route.rotating);
    CHECK(shooter->route.inPlace);
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(test_support::TwoUnits, "RotateSelected_Should_RotateAVehicleOneOctantPerPoll", "[battle][motion]")
{
    shooter->position.facing = board::standing(0);
    rotateSelected(*session, 3);
    for (int facing = 1; facing <= 3; facing++)
    {
        CAPTURE(facing);
        REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
        CHECK(board::facing(unitFrame(*shooter)) == facing);
    }
    REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
    CHECK(battle->activity.idle());
    CHECK(sameTile(shooter->position, Position{10, 10}));
}

TEST_CASE_METHOD(Squad, "RotateSelected_Should_RestoreAnAbsentMarkerWithoutRestartingAVisibleOne", "[battle][motion]")
{
    const int time = GENERATE(marker_state::markerAbsent, marker_state::markerDue, 0, 100);
    CAPTURE(time);
    battle->markerTime = time;
    rotateSelected(*session, 2);
    finish();
    CHECK(battle->markerTime == std::max(0, time));
}

TEST_CASE_METHOD(Squad, "RotateSelected_Should_WaitForTheLastWalkingSquadMember", "[battle][motion]")
{
    rotateSelected(*session, 2);
    auto & squadMember = shooter->squadMembers.front();
    squadMember.walking = true;
    squadMember.goalX = squadMember.x + 4;
    poll();
    CHECK(squadMember.goalX == squadMember.x + 4);
    CHECK(battle->activity.is(BattleActivity::Moving));
    squadMember.walking = false;
    finish();
    CHECK(std::ranges::count(events, Event{battle_event::RotatedInPlace{}}) == 1);
}

TEST_CASE_METHOD(Squad, "Move_Should_RotateAnArrivedSquadTowardsAnUnaffordableStep", "[battle][motion]")
{
    const bool arrived = GENERATE(false, true);
    CAPTURE(arrived);
    shooter->movementPoints = 1;
    shooter->arrived = arrived;
    CHECK_FALSE(submit(*game, battle_order::Move{.goal = {10, 11}}));
    CHECK(sameTile(shooter->position, Position{10, 10}));
    CHECK(board::facing(shooter->position.facing) == (arrived ? 4 : 0));
    CHECK(shooter->movementPoints == 1);
}

TEST_CASE_METHOD(Squad, "Charge_Should_LeaveEntrenchedPosition", "[battle][motion]")
{
    shooter->entrenched = true;
    REQUIRE(submit(*game, battle_order::Charge{.target = 1}));
    poll();
    CHECK_FALSE(shooter->entrenched);
    CHECK(shooter->squadMembers.back().walking);
}

TEST_CASE_METHOD(Squad, "Move_Should_RequireTheSquadToLeaveItsEntrenchmentFirst", "[battle][motion]")
{
    timing->idleCount.fill(1);
    timing->entrenched.front() = {.ms = {100}, .count = 1};
    shooter->entrenched = true;
    const battle_order::Move order{.goal = {.x = 10, .y = 9}};
    CHECK_FALSE(submit(*game, order));
    REQUIRE(submit(*game, battle_order::Unentrench{}));
    CHECK(submit(*game, order));
}

TEST_CASE_METHOD(Squad, "RotateSelected_Should_RotateTheSquadWithoutSpendingMovementPoints", "[battle][motion]")
{
    const int direction = GENERATE(1, 2, 4, 6, 7);
    CAPTURE(direction);
    rotateSelected(*session, direction);
    poll();
    finish();
    CHECK(board::facing(shooter->position.facing) == direction);
    CHECK(shooter->movementPoints == 8);
    CHECK(std::ranges::count(events, Event{battle_event::RotatedInPlace{}}) == 1);
}

TEST_CASE_METHOD(Squad, "RotateSelected_Should_KeepEntrenchedSquadMembersInCover", "[battle][motion]")
{
    shooter->entrenched = true;
    rotateSelected(*session, 2);
    finish();
    CHECK(shooter->entrenched);
    CHECK_FALSE(shooter->isWalking());
}

TEST_CASE_METHOD(Squad, "RotateSelected_Should_StartFromTheLastDisplayedPosition", "[battle][motion]")
{
    shooter->arrived = true;
    shooter->squadMembers.back() = {.x = 303, .y = 337};
    rotateSelected(*session, 2);
    poll();
    CHECK(shooter->squadMembers.back().x == 303);
    CHECK(shooter->squadMembers.back().y == 337);
}

TEST_CASE_METHOD(Squad, "Move_Should_CentreTheSquadAtADiagonalCrossingOnEitherTile", "[battle][motion]")
{
    const int end = GENERATE(0, 1, 2);
    CAPTURE(end);
    if (end == 1)
    {
        tile(10, 10).crossings = 0x100;
    }
    if (end == 2)
    {
        tile(11, 10).crossings = 0x400;
    }
    move(11, 10);
    const auto & squadLeader = shooter->squadMembers.back();
    REQUIRE(squadLeader.walking);
    const bool centred = (squadLeader.goalX == 336) && (squadLeader.goalY == 328);
    CHECK(centred == (end != 0));
}

TEST_CASE_METHOD(Squad, "Move_Should_UseTheSlopePoseOnly_If_AllSquadMembersCanWalkIt", "[battle][motion]")
{
    const bool uphill = GENERATE(false, true);
    const int available = GENERATE(0, 1, 2);
    CAPTURE(uphill, available);
    session->map.sets.front().kind = 1;
    tile(10, 10).flags = 0x80;
    tile(10, 9).flags = uphill ? 0x10 : 0;
    const size_t slope = uphill ? 1 : 2;
    timing->squadMembers = std::make_unique<UnitTiming>();
    if (available >= 1)
    {
        timing->drive.at(slope) = timing->walk;
    }
    if (available == 2)
    {
        timing->squadMembers->drive.at(slope) = timing->walk;
    }
    move(10, 9);
    REQUIRE(shooter->squadMembers.back().walking);
    const int inclined = uphill ? 0x2008 : 0x4008;
    CHECK(shooter->squadPose == (available == 2 ? inclined : 16));
}

TEST_CASE_METHOD(Squad, "StepBattle_Should_WalkAtTheSpeedOfTheUphillOrDownhillPose", "[battle][motion]")
{
    const bool uphill = GENERATE(false, true);
    CAPTURE(uphill);
    session->map.sets.front().kind = 1;
    tile(10, 10).flags = 0x80;
    tile(10, 9).flags = uphill ? 0x10 : 0;
    timing->drive.at(1).fill({.steps = {{{.ms = 9, .dy = -3}}}, .count = 1});
    timing->drive.at(2).fill({.steps = {{{.ms = 9, .dy = -1}}}, .count = 1});
    move(10, 9);
    const auto & squadLeader = shooter->squadMembers.back();
    REQUIRE(squadLeader.walking);
    const int start = squadLeader.y;
    REQUIRE(stepBattle(*game, 1, view));
    CHECK(squadLeader.y == start - (uphill ? 3 : 1));
}

TEST_CASE_METHOD(Squad, "Move_Should_EnterEachTileOnceWhileChainingSteps", "[battle][motion]")
{
    const int length = GENERATE(1, 2, 3);
    CAPTURE(length);
    move(10, 10 - length);
    finish();
    CHECK(shooter->position.y == 10 - length);
    CHECK(std::ranges::count(events, Event{battle_event::TileEntered{.unitIndex = 0}}) == length);
}

TEST_CASE_METHOD(Squad, "StepBattle_Should_WaitForSlowerSquadMembersAtTheMidpoint", "[battle][motion]")
{
    shooter->squadMemberDelays.front() = 100;
    move(10, 8);
    finish();
    CHECK(std::ranges::contains(events, Event{battle_event::SquadLeaderWaited{.unitIndex = 0}}));
    CHECK(shooter->position.y == 8);
}

TEST_CASE_METHOD(Squad, "DispatchActivity_Should_KeepMovingUntilTheLastStepEnds", "[battle][motion]")
{
    shooter->movementPoints = 2;
    move(10, 9);
    REQUIRE(shooter->movementPoints == 0);
    poll();
    REQUIRE(battle->activity.is(BattleActivity::Moving));
    walkUntil([this] { return shooter->position.y == 9; });
    poll();
    CHECK(battle->activity.is(BattleActivity::Moving));
    finish();
    CHECK(std::ranges::count(events, Event{battle_event::TileEntered{.unitIndex = 0}}) == 1);
}

TEST_CASE_METHOD(Squad, "StepBattle_Should_AllowSnapFireBetweenSquadStepsOnlyOutsideACharge", "[battle][motion]")
{
    const bool charging = GENERATE(false, true);
    CAPTURE(charging);
    shooter->squadMemberDelays = {0, 0, 0, 0, 1};
    target->position.y = 6;
    foe.flags = unit_type_flag::vehicle;
    foe.count = 1;
    foe.weapon.front() = &gun;
    foe.weaponsInSlot.front() = 1;
    foe.baseHitChance.front() = 80;
    target->shotsRemaining = target->snapFireShots = 1;
    approachEnemy(charging);
    const Event arrival = battle_event::TileEntered{.unitIndex = 0};
    walkUntil([this, &arrival] { return std::ranges::contains(events, arrival); });
    CHECK(shooter->position.y == 9);
    CHECK(target->snapFireShots == (charging ? 1 : 0));
}

TEST_CASE_METHOD(Squad, "Fire_Should_ReleaseTheSquadLeader_If_TheGunFacesItsTarget", "[battle][motion]")
{
    shooter->position.facing = board::standing(3);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    poll();
    REQUIRE(battle->shotCount == 1);
    CHECK_FALSE(shooter->squadMembers.back().walking);
    CHECK(shooter->arrived);
}

TEST_CASE_METHOD(Squad, "Fire_Should_RotateFromTheLastDisplayedSquadPosition", "[battle][motion]")
{
    const bool walking = GENERATE(false, true);
    CAPTURE(walking);
    shooter->arrived = !walking;
    shooter->squadMembers.back() = {.x = 303, .y = 337, .walking = walking};
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK(shooter->squadMembers.back().x == 303);
    CHECK(shooter->squadMembers.back().y == 337);
}

TEST_CASE_METHOD(Squad, "Move_Should_ReachTheNextTileAfterRotatingToFire", "[battle][motion]")
{
    shooter->position.facing = board::standing(3);
    shooter->squadMemberDelays = {0, 0, 0, 0, 1};
    type.baseHitChance.front() = 0;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    finish();
    REQUIRE(shooter->movementPoints >= 2);
    move(11, 11);
    finish();
    CHECK(shooter->position.x == 11);
    CHECK(shooter->position.y == 11);
}

TEST_CASE_METHOD(Squad, "DispatchActivity_Should_KeepTheShotInReserve_If_TheTargetIsLostDuringRotation", "[battle][motion]")
{
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    target->flags |= unit_flag::destroyed;
    poll();
    CHECK(battle->activity.idle());
    CHECK(shooter->shotsRemaining == 1);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Squad, "DispatchActivity_Should_CancelThePendingShot_If_ReviewBegins", "[battle][motion]")
{
    shooter->position.facing = board::standing(3);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    session->review = 1;
    poll();
    CHECK(battle->activity.idle());
    CHECK(shooter->shotsRemaining == 1);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Squad, "Fire_Should_WaitForTheLastOctantEvenAfterTheSquadHasStoppedWalking", "[battle][motion]")
{
    shooter->position.facing = board::standing(3);
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    for (int i = 0; (i < 100) && shooter->route.active; i++)
    {
        REQUIRE(stepBattle(*game, 10, view));
    }
    REQUIRE_FALSE(shooter->route.active);
    REQUIRE(battle->shotCount == 0);
    poll();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Squad, "Fire_Should_NotMoveEntrenchedSquadMembersToFaceTheTarget", "[battle][motion]")
{
    shooter->entrenched = true;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->activity.is(BattleActivity::RotatingToFire));
    CHECK_FALSE(shooter->isWalking());
    CHECK(shooter->entrenched);
}
