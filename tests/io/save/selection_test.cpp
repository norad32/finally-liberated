#include "fl/battle/battle_activity.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/save.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct SelectionSave : test_support::BattleSave
{
    const UnitType infantry{.flags = unit_type_flag::infantry};
    const UnitType flyer{.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft};

    SelectionSave()
    {
        auto & session = game->session;
        session.count = 1;
        session.units.front().unitType = &infantry;
        session.units.front().id = UnitId{0};
    }

    [[nodiscard]] std::string savedSelection() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // The four selection words precede empty effect and loss lists.
        REQUIRE(data.size() >= 24);
        return data.substr(data.size() - 24, 16);
    }
};

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectSelectionOfMissingUnit", "[io][save][selection]")
{
    checkDamage([](auto & battle) { battle.selection.selected = 99; }, "the selected unit doesn't exist");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_LeaveRoutedOpponentReadyForItsOwnPhase", "[io][save][selection]")
{
    REQUIRE(load(
        [](auto & battle)
        {
            battle.battle.activity = std::to_underlying(BattleActivity::MovingRoutedUnits);
            unitOf(battle, 1).unit.flags |= unit_flag::routed | unit_flag::routMovePending;
        }));
    CHECK(game->session.units.at(1).movementPoints == 10);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_KeepIncomingSelectionDuringReviewHandover", "[io][save][selection]")
{
    game->session.battle->activity.handOver();
    game->session.review = 1;
    game->session.currentPlayer = 1;
    REQUIRE(load([](auto & battle) { battle.selection.selected = 19; }));
    CHECK(game->session.selected == 1);
    CHECK_FALSE(game->session.battle->noSelection);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RestorePlayerHandover_If_ViewerIsIncomingPlayer", "[io][save][selection]")
{
    game->session.battle->activity.handOver();
    REQUIRE(load([](auto & battle) { battle.selection.selected = 19; }));
    CHECK(game->session.battle->activity.is(BattleActivity::Handover));
    CHECK(game->session.selected == 1);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_SelectActiveStrikeCraft_If_ItWasNotSelected", "[io][save][selection]")
{
    addActiveAirStrike();
    const auto selected = GENERATE(0U, 18U);
    const auto repairs = load([selected](auto & battle) { battle.selection.selected = selected; });
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"flyer 23 was in the air without being selected"});
    CHECK(game->session.units.at(game->session.selected).id == UnitId{23});
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RecallStrikeCraft_If_NoGroundUnitSurvived", "[io][save][selection]")
{
    addActiveAirStrike();
    auto & session = game->session;
    session.units.front().detached = true;
    session.armies.front().detachmentFlags.front() = detachment_flag::empty;
    session.battle->priorSelection = -1;
    const auto repairs = load();
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"flyer 23 was in the air without an order"});
    CHECK(session.battle->airStrikeUnit == nullptr);
    CHECK(session.units.front().position.y == -2);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RecallSecondStrikeCraftWithoutAnotherOrder", "[io][save][selection]")
{
    addActiveAirStrike();
    auto & session = game->session;
    auto & army = session.armies.front();
    army.cards.at(2) = &cards.back();
    army.detachmentSlots.at(2) = army.roster.serial.at(2) = 3;
    army.baseline.at(2) = 100;
    army.detachmentFlags.at(2) = detachment_flag::parked;
    auto & extra = session.units.at(session.count++);
    extra = session.units.at(2);
    extra.detachment = 2;
    extra.id = UnitId{24};
    extra.position.x = extra.route.goal.x = 14;

    const auto repairs = load();
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"flyer 24 was in the air without an order"});
    REQUIRE(session.battle->airStrikeUnit);
    CHECK(session.battle->airStrikeUnit->id == UnitId{23});
    CHECK(session.units.at(2).position.y == -2);
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_WriteNullSelection_If_NoUnitIsSelected", "[io][save][selection]")
{
    CHECK(savedSelection().starts_with("\0\0\0\0"sv));
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_WriteOne_If_UnitZeroIsSelected", "[io][save][selection]")
{
    game->session.battle->noSelection = false;
    CHECK(savedSelection().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_LinkFlyerToPriorUnitById_If_AirStrikeIsActive", "[io][save][selection]")
{
    auto & session = game->session;
    session.count = 2;
    session.units.front().id = UnitId{18};
    auto & flight = session.units.at(1);
    flight.id = UnitId{21};
    flight.unitType = &flyer;
    flight.flags = unit_flag::flyer | 0x400000U;
    session.selected = 1;
    session.battle->noSelection = false;
    session.battle->airStrikeUsed = true;
    session.battle->airStrikeUnit = &flight;
    session.battle->priorSelection = 0;

    CHECK(savedSelection() == "\x16\0\0\0\0\0\0\0\x01\0\0\0\x13\0\0\0"sv);
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_KeepLaterTarget", "[io][save][selection]")
{
    game->session.battle->laterTarget = 7;
    CHECK(savedSelection() == "\0\0\0\0\x07\0\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(SelectionSave,
                 "SaveSlot_Should_KeepAirStrikeUseWithoutPriorSelection_If_FlyerWasRecalled",
                 "[io][save][selection]")
{
    game->session.battle->noSelection = false;
    game->session.battle->airStrikeUsed = true;
    CHECK(savedSelection().ends_with("\x01\0\0\0\0\0\0\0"sv));
}
