#include "fl/battle.hpp"
#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>

namespace
{

using test_support::BattleSave;

} // namespace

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

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_RejectEmptyTitleBeforeDrawingTemporaryName", "[io][save][slot]")
{
    static bool observed;
    observed = false;
    game->rng.observe = [](const char *, uint32_t, uint32_t, int) { observed = true; };
    REQUIRE_FALSE(saveSlot(game.get(), 0, ""));
    CHECK_FALSE(observed);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_AllowLongestTerminatedManualTitle", "[io][save][slot]")
{
    game->session.side = faction_id::imperial;
    game->session.faction.front() = faction_id::imperial;
    game->session.faction.at(1) = faction_id::ork;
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
