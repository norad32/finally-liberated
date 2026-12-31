#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <string_view>

namespace
{

using test_support::BattleSave;
using test_support::EditedBattle;
using std::literals::string_view_literals::operator""sv;

// Version 1090, one empty Quick Battle roster and no buildings.
constexpr size_t objectiveOffset = 6523;

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectExcessObjectivesInQuickBattle", "[io][save][objectives]")
{
    checkDamage([](auto & battle) { battle.objectives.resize(map_limits::objectiveSlots + 1); }, "number of objectives");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_IdentifyObjectiveOutsideMap", "[io][save][objectives]")
{
    const bool column = GENERATE(false, true);
    checkDamage(
        [column](auto & battle)
        {
            battle.objectives.resize(2);
            auto & objective = battle.objectives.back();
            (column ? objective.x : objective.y) = 128;
        },
        column ? "objective 2: column" : "objective 2: row");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownObjectiveOwner", "[io][save][objectives]")
{
    const int owner = GENERATE(-2, 2);
    checkDamage([owner](auto & battle) { battle.objectives.emplace_back().owner = owner; }, "objective 1: owner");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNonzeroReservedObjectiveField", "[io][save][objectives]")
{
    checkDamage([](auto & battle) { battle.objectives.emplace_back().unused = 1; }, "objective 1: unused value");
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WritePlayerCountImmediatelyAfterEmptyObjectiveList", "[io][save][objectives]")
{
    REQUIRE(store());
    CHECK(read("0.dat").substr(objectiveOffset, 8) == "\0\0\0\0\x02\0\0\0"sv);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_KeepOwnersPairedWithReversedObjectives", "[io][save][objectives]")
{
    auto & session = game->session;
    session.quickBattleRegion.objectiveCount = 2;
    session.quickBattleRegion.objectives.front() = {14, 27};
    session.quickBattleRegion.objectives.at(1) = {60, 19};
    session.objectiveOwner.front() = 0;
    session.objectiveOwner.at(1) = 1;

    REQUIRE(store());
    constexpr auto expected = "\x02\0\0\0"
                              "\0\0\0\0\x3c\0\0\0\x13\0\0\0\x01\0\0\0"
                              "\0\0\0\0\x0e\0\0\0\x1b\0\0\0\0\0\0\0"sv;
    CHECK(read("0.dat").substr(objectiveOffset, expected.size()) == expected);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WriteAllOwnerBitsSet_If_ObjectiveIsUnclaimed", "[io][save][objectives]")
{
    game->session.quickBattleRegion.objectiveCount = 1;
    game->session.quickBattleRegion.objectives.front() = {8, 12};
    game->session.objectiveOwner.front() = -1;

    REQUIRE(store());
    CHECK(read("0.dat").substr(objectiveOffset + 16, 4) == "\xff\xff\xff\xff"sv);
}
