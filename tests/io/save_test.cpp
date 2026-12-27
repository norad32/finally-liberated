#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "fl/platform/files.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using test_support::BattleSave;

struct ManualSlot : BattleSave
{
    ManualSlot()
    {
        game->session.side = faction_id::imperial;
        game->session.armies.front().faction = faction_id::imperial;
        game->session.armies.at(1).faction = faction_id::ork;
    }

    [[nodiscard]] SaveRow listedSlot() const
    {
        std::vector<SaveRow> rows;
        int highest = 0;
        REQUIRE(listSlots(root.c_str(), rows, &highest));
        REQUIRE(rows.size() == 1);
        return rows.front();
    }
};

} // namespace

TEST_CASE_METHOD(ManualSlot, "ListSlots_Should_ReturnNewTitle_If_ManualSaveIsOverwritten", "[io][save][roundtrip]")
{
    REQUIRE(saveSlot(game.get(), 7, "Before the attack"));
    REQUIRE(saveSlot(game.get(), 7, "Victory"));
    const auto slot = listedSlot();
    CHECK(std::string_view{slot.title.data()} == "Victory");
}

TEST_CASE_METHOD(ManualSlot, "ListSlots_Should_KeepManualTitle_If_ReplacementIsRejected", "[io][save][roundtrip]")
{
    REQUIRE(saveSlot(game.get(), 7, "Before the attack"));
    REQUIRE_FALSE(saveSlot(game.get(), 7, ""));
    const auto slot = listedSlot();
    CHECK(std::string_view{slot.title.data()} == "Before the attack");
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RetryTemporaryNameCollision", "[io][save][slot]")
{
    // A new game's first temporary filename is 00000.TMP.
    write("00000.TMP", "occupied");
    static int draws;
    draws = 0;
    game->rng.observe = [](const char *, uint32_t, uint32_t, int) { draws++; };
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(draws == 2);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_LeaveOccupiedTemporaryFileIntact", "[io][save][slot]")
{
    write("00000.TMP", "occupied");
    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("00000.TMP") == "occupied");
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_StopAfterFirstDraw_If_SaveDirectoryIsMissing", "[io][save][slot]")
{
    const auto missing = root / "missing";
    game->saves = missing.c_str();
    static int draws;
    draws = 0;
    game->rng.observe = [](const char *, uint32_t, uint32_t, int) { draws++; };
    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(draws == 1);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RejectEmptyTitleBeforeDrawingTemporaryName", "[io][save][slot]")
{
    static bool observed;
    observed = false;
    game->rng.observe = [](const char *, uint32_t, uint32_t, int) { observed = true; };
    REQUIRE_FALSE(saveSlot(game.get(), 0, ""));
    CHECK_FALSE(observed);
}

TEST_CASE_METHOD(ManualSlot, "SaveSlot_Should_AllowLongestTerminatedManualTitle", "[io][save][slot]")
{
    const std::string title(23, 'A');
    REQUIRE(saveSlot(game.get(), 1, title.c_str()));
    CHECK(read("1.dat").starts_with(title + '\0'));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RejectTitleWithoutSpaceForTerminator", "[io][save][slot]")
{
    const std::string title(24, 'A');
    CHECK_FALSE(saveSlot(game.get(), 0, title.c_str()));
}

TEST_CASE_METHOD(BattleSave, "LoadSlot_Should_LeaveSaveDirectoryEmpty_If_SlotIsMissing", "[io][save][slot]")
{
    REQUIRE_FALSE(loadSlot(game.get(), 1));
    CHECK(std::filesystem::is_empty(root));
}
