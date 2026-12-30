#include "fl/battle/event.hpp"
#include "fl/battle/selection.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>

namespace
{

struct Selection : test_support::TwoUnits
{
    Unit * second = &add(type, 0, {.x = 6, .y = 6});

    Selection()
    {
        second->shotsRemaining = 1;
        recordEvents();
    }

    [[nodiscard]] bool reported(const Event & event) const { return std::ranges::contains(events, event); }
};

} // namespace

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_SelectAUnitWithOnlyMovementLeft", "[battle][selection]")
{
    second->movementPoints = 1;
    second->shotsRemaining = 0;
    CHECK(eligibleUnit(*session, 0, false) == 2);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_SkipUnitsThatCannotAct", "[battle][selection]")
{
    const auto status = GENERATE(unit_flag::embarked, unit_flag::destroyed, unit_flag::done);
    CAPTURE(status);
    second->flags |= status;
    CHECK(eligibleUnit(*session, 0, false) == 0);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_RejectAnEnemyEvenWithShotsRemaining", "[battle][selection]")
{
    shooter->shotsRemaining = 0;
    target->shotsRemaining = 1;
    second->shotsRemaining = 0;
    CHECK(eligibleUnit(*session, -1, false) == -1);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_SkipFinishedDetachmentsInDetachmentMode", "[battle][selection]")
{
    second->detachment = 1;
    session->armies.front().detachmentFlags.at(1) = detachment_flag::done;
    CHECK(eligibleUnit(*session, 0, true) == 0);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_StayWithTheActivatedDetachment", "[battle][selection]")
{
    second->detachment = 1;
    session->detachmentActivated = 1;
    CHECK(eligibleUnit(*session, 0, true) == 0);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_AllowAnotherDetachmentBeforeActivation", "[battle][selection]")
{
    second->detachment = 1;
    CHECK(eligibleUnit(*session, 0, true) == 2);
}

TEST_CASE_METHOD(Selection, "EligibleUnit_Should_StartAtTheFirstAvailableDetachment_If_NoneWasSelected", "[battle][selection]")
{
    session->detachmentActivated = 1;
    CHECK(eligibleUnit(*session, -1, true) == 0);
}

TEST_CASE_METHOD(Selection, "ReplaceSelected_Should_PreferAnotherMemberOfTheSameDetachment", "[battle][selection]")
{
    shooter->flags |= unit_flag::destroyed;
    replaceSelected(*game);
    CHECK(session->selected == 2);
}

TEST_CASE_METHOD(Selection, "ReplaceSelected_Should_KeepTheFirstMember_If_TheDetachmentIsSpent", "[battle][selection]")
{
    session->selected = 2;
    shooter->shotsRemaining = 0;
    second->flags |= unit_flag::destroyed;
    replaceSelected(*game);
    CHECK(session->selected == 0);
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_ReportNextUnit", "[battle][selection]")
{
    cycleUnit(*game, 0);
    CHECK(session->selected == 2);
    CHECK(reported(battle_event::SelectionLeft{}));
    CHECK(reported(battle_event::UnitSelected{.unitIndex = 2}));
    CHECK(battle->markerTime == marker_state::markerDue);
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_SelectTheFirstAvailableUnitWithoutLeavingAnother", "[battle][selection]")
{
    shooter->shotsRemaining = 0;
    cycleUnit(*game, -1);
    REQUIRE(session->selected == 2);
    CHECK_FALSE(reported(battle_event::SelectionLeft{}));
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_SkipThePreviousUnit_If_ItWasLostDuringAnAirStrike", "[battle][selection]")
{
    battle->airStrikeUnit = &add(type, 0, {.x = 2, .y = 2});
    battle->priorSelection = 0;
    session->selected = 3;
    shooter->detached = true;
    shooter->flags |= unit_flag::destroyed;
    cycleUnit(*game, 3);
    CHECK(session->selected == 2);
}

TEST_CASE_METHOD(Selection, "ReplaceSelected_Should_EndTheAirStrikeBeforeChoosingAReplacement", "[battle][selection]")
{
    battle->airStrikeUnit = &add(type, 0, {.x = 2, .y = 2});
    battle->priorSelection = 2;
    session->selected = 3;
    replaceSelected(*game);
    CHECK(session->selected == 2);
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_KeepSelection_If_NoOtherUnitCanAct", "[battle][selection]")
{
    second->shotsRemaining = 0;
    cycleUnit(*game, 0);
    CHECK(session->selected == 0);
    CHECK(events.empty());
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_ReturnToEarlierUnit_If_AirStrikeEnds", "[battle][selection]")
{
    battle->airStrikeUnit = &add(type, 0, {.x = 2, .y = 2});
    battle->priorSelection = 0;
    session->selected = 3;
    cycleUnit(*game, 3);
    CHECK(session->selected == 0);
    CHECK(reported(battle_event::AirStrikeEnded{.unitIndex = 0}));
    CHECK(battle->markerTime == marker_state::markerDue);
}

TEST_CASE_METHOD(Selection, "AimSelected_Should_ReportTarget_If_UnitHadNone", "[battle][selection]")
{
    aimSelected(*game);
    CHECK(reported(battle_event::TargetFound{.unitIndex = 0}));
    events.clear();
    aimSelected(*game);
    CHECK(events.empty());
}
