#include "fl/battle/event.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/battle_view/unit_view.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>

namespace
{

struct Poses : test_support::Skirmish
{
    [[nodiscard]] UnitView & view() const { return session->viewOf(*shooter); }
};

} // namespace

TEST_CASE_METHOD(Poses, "PositionSquadMembers_Should_RestartAnimation", "[battle_view][poses]")
{
    view().poseFrame.fill(3);
    view().poseDelay.fill(40);
    positionSquadMembers(*game, *shooter);
    CHECK(std::ranges::count(view().poseFrame, 0) == board::squadMembers);
    CHECK(std::ranges::count(view().poseDelay, 0) == board::squadMembers);
}

TEST_CASE_METHOD(Poses, "Listen_Should_LetEachSquadMemberRecoilForItsOwnTime", "[battle_view][poses]")
{
    shooter->flags |= unit_flag::squad;
    shooter->squadMemberDelays = {1, 2, 3, 4, 5};
    game->events(battle_event::RecoilStarted{.unitIndex = 0, .durationMs = 100, .frames = 2});
    CHECK(view().poseDelay.front() == -102);
    CHECK(view().poseDelay.at(board::squadLeader) == -110);
}

TEST_CASE_METHOD(Poses, "Listen_Should_KeepFrameOfSquadMember_If_ItsPlaceStaysTheSame", "[battle_view][poses]")
{
    timing->idleCount.fill(4);
    shooter->flags |= unit_flag::squad;
    shooter->squadMemberDelays.fill(1);
    view().poseFrame.fill(1);
    view().poseDelay.fill(40);
    battle_event::SquadSnapped snapped{.unitIndex = 0, .previousPlaces = shooter->memberOffsets};
    snapped.previousPlaces.front() = {5, 5};
    game->events(snapped);
    CHECK(view().poseFrame.front() == 0);
    CHECK(view().poseFrame.at(1) == 2);
}

TEST_CASE_METHOD(Poses, "Listen_Should_ShowRecalledAircraftLeaving", "[battle_view][poses]")
{
    game->events(battle_event::AircraftRecalled{.unitIndex = 0, .x = 320, .ground = 64, .distance = 320});
    CHECK(view().returning.remaining == 320);
    game->events(battle_event::AircraftLaunched{.unitIndex = 0});
    CHECK(view().returning.remaining == 0);
}
