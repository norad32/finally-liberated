#include "fl/battle/state.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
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

// Version 1090, after the single empty Quick Battle roster and presence words.
constexpr size_t battleOffset = 6477;

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectViewerWithoutHumanRoster", "[io][save][battle]")
{
    const unsigned viewer = GENERATE(2U, 4U);
    checkDamage([viewer](auto & battle) { battle.battle.viewer = viewer; }, "isn't played by a human");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectMixedWeaponBankMask", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.bankMask = 0xff; }, "weapon mask 0xff");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectTurnOutsideBattleLimits", "[io][save][battle]")
{
    const int turn = GENERATE(0, 4098);
    checkDamage([turn](auto & battle) { battle.battle.turn = turn; }, "turn");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectIdleBattleDuringAnotherPlayersPhase", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.currentPlayer = 1; }, "current player 1 instead of 0");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectPlayerOutsideArmyTable", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.currentPlayer = -1; }, "current player -1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownReviewState", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.review = 3; }, "review 3");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectInvalidDetachmentActivationFlag", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.detachmentActivated = 2; }, "detachment activation flag 2");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownBattleActivity", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.activity = 256; }, "battle activity 256");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNonzeroReservedBattleField", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.unused = 1; }, "unused value 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectQuickBattleInOpeningRegion", "[io][save][battle]")
{
    checkDamage([](auto & battle) { battle.battle.region = 0; }, "region 0");
}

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
