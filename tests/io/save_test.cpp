#include "fl/game.hpp"
#include "fl/platform/files.hpp"
#include "support/battle_save.hpp"
#include "support/quick_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using test_support::BattleSave;

struct ManualSlot : test_support::QuickBattle
{
    [[nodiscard]] SaveRow listedSaveSlot() const
    {
        std::vector<SaveRow> rows;
        int highest = 0;
        REQUIRE(listSaveSlots(root.c_str(), rows, &highest));
        REQUIRE(rows.size() == 1);
        return rows.front();
    }
};

} // namespace

TEST_CASE_METHOD(ManualSlot, "ListSaveSlots_Should_ReturnNewTitle_If_ManualSaveIsOverwritten", "[io][save][roundtrip]")
{
    REQUIRE(saveSlot(game.get(), 7, "Before the attack"));
    REQUIRE(saveSlot(game.get(), 7, "Victory"));
    const auto saveRow = listedSaveSlot();
    CHECK(std::string_view{saveRow.title.data()} == "Victory");
}

TEST_CASE_METHOD(ManualSlot, "ListSaveSlots_Should_KeepManualTitle_If_ReplacementIsRejected", "[io][save][roundtrip]")
{
    REQUIRE(saveSlot(game.get(), 7, "Before the attack"));
    REQUIRE_FALSE(saveSlot(game.get(), 7, ""));
    const auto saveRow = listedSaveSlot();
    CHECK(std::string_view{saveRow.title.data()} == "Before the attack");
}

TEST_CASE_METHOD(test_support::QuickBattle, "SaveSlot_Should_RetryTemporaryNameCollision", "[io][save][save-slot]")
{
    // A new game's first temporary filename is 00000.TMP.
    write("00000.TMP", "occupied");
    static int draws;
    draws = 0;
    game->random.observe = [](const char *, uint32_t, uint32_t, int) { draws++; };
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(draws == 2);
}

TEST_CASE_METHOD(test_support::QuickBattle, "SaveSlot_Should_LeaveOccupiedTemporaryFileIntact", "[io][save][save-slot]")
{
    write("00000.TMP", "occupied");
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("00000.TMP") == "occupied");
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_StopAfterFirstDraw_If_SaveDirectoryIsMissing", "[io][save][save-slot]")
{
    const auto missing = root / "missing";
    game->saves = missing.c_str();
    static int draws;
    draws = 0;
    game->random.observe = [](const char *, uint32_t, uint32_t, int) { draws++; };
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(draws == 1);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RejectEmptyTitleBeforeDrawingTemporaryName", "[io][save][save-slot]")
{
    static bool observed;
    observed = false;
    game->random.observe = [](const char *, uint32_t, uint32_t, int) { observed = true; };
    REQUIRE_FALSE(saveSlot(game.get(), 0, ""));
    CHECK_FALSE(observed);
}

TEST_CASE_METHOD(ManualSlot, "SaveSlot_Should_AllowLongestTerminatedManualTitle", "[io][save][save-slot]")
{
    const std::string title(23, 'A');
    REQUIRE(saveSlot(game.get(), 1, title.c_str()));
    CHECK(read("1.dat").starts_with(title + '\0'));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RejectTitleWithoutSpaceForTerminator", "[io][save][save-slot]")
{
    const std::string title(24, 'A');
    CHECK_FALSE(saveSlot(game.get(), 0, title.c_str()));
}

TEST_CASE_METHOD(BattleSave, "LoadSlot_Should_LeaveSaveDirectoryEmpty_If_SaveSlotIsMissing", "[io][save][save-slot]")
{
    REQUIRE_FALSE(loadSlot(game.get(), 1));
    CHECK(std::filesystem::is_empty(root));
}
