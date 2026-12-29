#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using test_support::BattleSave;

// A version-1090 tactical save ending immediately after the session flags.
// It advertises a 2500-point Imperial Quick Battle.
constexpr std::string_view shortSaveSlot{"Short\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
                                         "\x42\x04\0\0\x01\0\0\0\x20\x03\0\0"
                                         "\xc4\x09\0\0\xa4\x06\0\0\x06\0\0\0",
                                         48};

} // namespace

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_KeepLegacyTitleBytes_If_Autosaving", "[io][save][header]")
{
    REQUIRE(store());

    constexpr std::string_view title{"AUTOSAVE\0sav\\0.dat\0NewPl", 24};
    CHECK(read("0.dat").starts_with(title));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_ZeroPadManualTitle", "[io][save][header]")
{
    game->session.armyType = army_type::imperial;
    game->session.armies.front().armyType = army_type::imperial;
    game->session.armies.at(1).armyType = army_type::ork;

    REQUIRE(store(1));
    CHECK(read("1.dat").starts_with("Battle" + std::string(18, '\0')));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WritePlayModeAfterSession", "[io][save][header]")
{
    game->playMode = 1;

    REQUIRE(store());
    CHECK(read("0.dat").substr(2327, 4) == std::string_view("\x01\0\0\0", 4));
}

TEST_CASE_METHOD(BattleSave, "LoadSlot_Should_KeepBattleSaveIntact_If_SessionIsTruncated", "[io][save][header]")
{
    REQUIRE(store());
    const auto before = read("0.dat");
    write("1.dat", shortSaveSlot);

    REQUIRE_FALSE(loadSlot(game.get(), 1));
    REQUIRE(store());
    CHECK(read("0.dat") == before);
}

TEST_CASE_METHOD(BattleSave, "LoadSlot_Should_RetainPartialSessionValues_If_MenuLoadIsShort", "[io][save][header]")
{
    auto battle = std::move(game->session.battle);
    write("1.dat", shortSaveSlot);

    REQUIRE_FALSE(loadSlot(game.get(), 1));
    game->session.battle = std::move(battle);
    REQUIRE(store());
    CHECK(read("0.dat").substr(36, 12) == shortSaveSlot.substr(36, 12));
}

TEST_CASE_METHOD(BattleSave, "LoadSlot_Should_IgnorePartialSessionValues_If_VersionIsUnsupported", "[io][save][header]")
{
    auto battle = std::move(game->session.battle);
    std::string older{shortSaveSlot};
    older.at(24) = '\x41';
    write("1.dat", older);

    REQUIRE_FALSE(loadSlot(game.get(), 1));
    game->session.battle = std::move(battle);
    REQUIRE(store());
    CHECK(read("0.dat").substr(36, 8) == std::string(8, '\0'));
}
