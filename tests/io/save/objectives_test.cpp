#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>

namespace
{

using test_support::BattleSave;
using std::literals::string_view_literals::operator""sv;

// Version 1090, one empty Quick Battle roster and no structures.
constexpr size_t objectiveOffset = 6523;

} // namespace

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WritePlayerCountImmediatelyAfterEmptyObjectiveList", "[io][save][objectives]")
{
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat").substr(objectiveOffset, 8) == "\0\0\0\0\x02\0\0\0"sv);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_KeepOwnersPairedWithReversedObjectives", "[io][save][objectives]")
{
    auto & session = game->session;
    session.skirmish.objective_count = 2;
    session.skirmish.objectives.front() = {14, 27};
    session.skirmish.objectives.at(1) = {60, 19};
    session.objective_owner.front() = 0;
    session.objective_owner.at(1) = 1;

    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    constexpr auto expected = "\x02\0\0\0"
                              "\0\0\0\0\x3c\0\0\0\x13\0\0\0\x01\0\0\0"
                              "\0\0\0\0\x0e\0\0\0\x1b\0\0\0\0\0\0\0"sv;
    CHECK(read("0.dat").substr(objectiveOffset, expected.size()) == expected);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WriteAllOwnerBitsSet_If_ObjectiveIsUnclaimed", "[io][save][objectives]")
{
    game->session.skirmish.objective_count = 1;
    game->session.skirmish.objectives.front() = {8, 12};
    game->session.objective_owner.front() = -1;

    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat").substr(objectiveOffset + 16, 4) == "\xff\xff\xff\xff"sv);
}
