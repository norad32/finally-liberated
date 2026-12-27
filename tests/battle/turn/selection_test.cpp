#include "battle/turn/selection.hpp"
#include "fl/battle.hpp"
#include "fl/battle/event.hpp"
#include "fl/game.hpp"
#include "fl/render/sprites.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct Selection : test_support::Skirmish
{
    Unit * second = &add(type, 0, {.x = 6, .y = 6});

    Selection()
    {
        second->uses = 1;
        recordEvents();
    }

    [[nodiscard]] bool reported(const Event & event) const { return std::ranges::contains(events, event); }
};

} // namespace

TEST_CASE_METHOD(Selection, "CycleUnit_Should_ReportNextUnit", "[battle][selection]")
{
    cycleUnit(game.get(), 0);
    CHECK(session->selected == 2);
    CHECK(reported(battle_event::SelectionLeft{}));
    CHECK(reported(battle_event::UnitSelected{.unitIndex = 2}));
    CHECK(battle->marker_time == marker_state::markerDue);
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_KeepSelection_If_NoOtherUnitCanAct", "[battle][selection]")
{
    second->uses = 0;
    cycleUnit(game.get(), 0);
    CHECK(session->selected == 0);
    CHECK(events.empty());
}

TEST_CASE_METHOD(Selection, "CycleUnit_Should_ReturnToEarlierUnit_If_StrikeEnds", "[battle][selection]")
{
    battle->sortie = &add(type, 0, {.x = 2, .y = 2});
    battle->priorSelection = 0;
    session->selected = 3;
    cycleUnit(game.get(), 3);
    CHECK(session->selected == 0);
    CHECK(reported(battle_event::StrikeEnded{.unitIndex = 0}));
    CHECK(battle->marker_time == marker_state::markerDue);
}

TEST_CASE_METHOD(Selection, "AimSelected_Should_ReportTarget_If_UnitHadNone", "[battle][selection]")
{
    aimSelected(*game);
    CHECK(reported(battle_event::TargetFound{.unitIndex = 0}));
    events.clear();
    aimSelected(*game);
    CHECK(events.empty());
}
