#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct SelectionSave : test_support::BattleSave
{
    const UnitType infantry{.flags = unit_type_flag::infantry};
    const UnitType aircraft{.flags = unit_type_flag::aircraft | unit_type_flag::strikeCraft};

    SelectionSave()
    {
        auto & session = game->session;
        session.count = 1;
        session.units.front().unitType = &infantry;
        session.units.front().id = UnitId{0};
    }

    [[nodiscard]] std::string savedSelection() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // The four selection words precede empty effect and casualty lists.
        REQUIRE(data.size() >= 24);
        return data.substr(data.size() - 24, 16);
    }
};

} // namespace

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_WriteNullSelection_If_NoUnitIsSelected", "[io][save][selection]")
{
    CHECK(savedSelection().starts_with("\0\0\0\0"sv));
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_WriteOne_If_UnitZeroIsSelected", "[io][save][selection]")
{
    game->session.battle->no_selection = false;
    CHECK(savedSelection().starts_with("\x01\0\0\0"sv));
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_LinkAircraftToPriorUnitById_If_StrikeIsActive", "[io][save][selection]")
{
    auto & session = game->session;
    session.count = 2;
    session.units.front().id = UnitId{18};
    auto & flight = session.units.at(1);
    flight.id = UnitId{21};
    flight.unitType = &aircraft;
    flight.flags = unit_flag::aircraft | 0x400000U;
    session.selected = 1;
    session.battle->no_selection = false;
    session.battle->strikeUsed = true;
    session.battle->sortie = &flight;
    session.battle->priorSelection = 0;

    CHECK(savedSelection() == "\x16\0\0\0\0\0\0\0\x01\0\0\0\x13\0\0\0"sv);
}

TEST_CASE_METHOD(SelectionSave, "SaveSlot_Should_KeepLaterTarget", "[io][save][selection]")
{
    game->session.battle->laterTarget = 7;
    CHECK(savedSelection() == "\0\0\0\0\x07\0\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(SelectionSave,
                 "SaveSlot_Should_KeepStrikeUseWithoutPriorSelection_If_AircraftWasRecalled",
                 "[io][save][selection]")
{
    game->session.battle->no_selection = false;
    game->session.battle->strikeUsed = true;
    CHECK(savedSelection().ends_with("\x01\0\0\0\0\0\0\0"sv));
}
