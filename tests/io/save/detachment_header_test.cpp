#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct DetachmentSave : test_support::BattleSave
{
    const UnitType first{.key = 202, .flags = unit_type_flag::infantry};
    const UnitType second{.key = 101, .flags = unit_type_flag::infantry};
    const DetachmentCard card{.key = 123, .count = 3, .unitTypes = {&first, &second, &first}};

    DetachmentSave()
    {
        auto & session = game->session;
        session.armies.at(1).companies = 1;
        session.armies.at(1).cards.front() = &card;
        session.armies.at(1).detachmentSlots.front() = 3;
        session.count = 3;
        session.units.front() = {.unitType = &first, .armyIndex = 1, .id = UnitId{0}};
        session.units.at(1) = {.unitType = &first, .armyIndex = 1, .id = UnitId{1}};
        session.units.at(2) = {.unitType = &second, .armyIndex = 1, .id = UnitId{2}};
    }

    [[nodiscard]] std::string savedDetachment() const
    {
        REQUIRE(store());
        // Version 1090, after the empty human roster, two players and one company header.
        return read("0.dat").substr(6693, 42);
    }
};

} // namespace

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_ListDistinctUnitTypesInCardOrder", "[io][save][detachment]")
{
    CHECK(savedDetachment().substr(26, 8) == "\xca\0\x65\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_ExcludeDetachedUnitsFromLiveCounts", "[io][save][detachment]")
{
    game->session.units.front().detached = true;
    CHECK(savedDetachment().substr(34, 8) == "\x01\0\x01\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_IncludeMissingUnitsInDetachmentSize", "[io][save][detachment]")
{
    game->session.count = 2;
    game->session.armies.at(1).missingUnits.front() = 1;
    CHECK(savedDetachment().substr(2, 2) == "\x03\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_KeepOneBasedDetachmentSlot", "[io][save][detachment]")
{
    CHECK(savedDetachment().substr(14, 2) == "\x03\0"sv);
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_StripPoseFlagsFromDetachmentFacing", "[io][save][detachment]")
{
    game->session.armies.at(1).anchors.front().facing = 0x15;
    CHECK(savedDetachment().starts_with("\x05\0"sv));
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_RejectSplitUnitTypeRuns", "[io][save][detachment]")
{
    game->session.units.at(1).unitType = &second;
    game->session.units.at(2).unitType = &first;
    CHECK_FALSE(saveSlot(game.get(), 0, "Battle"));
}

TEST_CASE_METHOD(DetachmentSave, "SaveSlot_Should_PreserveAutosave_If_UnitTypeExceedsCardCapacity", "[io][save][detachment]")
{
    write("0.dat", "previous");
    game->session.units.at(2).unitType = &first;

    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
