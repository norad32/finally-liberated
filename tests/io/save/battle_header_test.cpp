#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>

namespace
{

using test_support::BattleSave;
using std::literals::string_view_literals::operator""sv;

// Version 1090, after the single empty Quick Battle roster and presence words.
constexpr size_t battleOffset = 6477;

} // namespace

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_KeepOutgoingViewer_If_HandingOverToAi", "[io][save][battle]")
{
    game->session.viewer = 0;
    game->session.currentPlayer = 1;
    game->session.battle->activity.handOver();

    REQUIRE(store());
    CHECK(read("0.dat").substr(battleOffset, 8) == "\0\0\0\0\x0c\0\0\0"sv);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WriteFourthWeaponBankAsMask", "[io][save][battle]")
{
    game->session.battle->bank = weapon_bank::tertiary;

    REQUIRE(store());
    CHECK(read("0.dat").substr(battleOffset + 16, 4) == "\0\xf0\0\0"sv);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_KeepReducedZoom", "[io][save][battle]")
{
    game->session.zoom = 4;

    REQUIRE(store());
    CHECK(read("0.dat").substr(battleOffset + 40, 4) == "\x04\0\0\0"sv);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_AcceptLastQuickBattleTurn", "[io][save][battle]")
{
    game->session.turn = 4096;
    CHECK(isAllowed());
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_PreserveAutosave_If_QuickBattleExceedsTurnLimit", "[io][save][battle]")
{
    write("0.dat", "previous");
    game->session.turn = 4097;

    REQUIRE_FALSE(isAllowed());
    CHECK(read("0.dat") == "previous");
}
