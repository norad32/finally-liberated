#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>

using test_support::BattleSave;

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WriteFallenInLossOrder", "[io][save][fallen]")
{
    auto & battle = *game->session.battle;
    battle.fallen_count = 2;
    battle.recorded_count = 2;
    battle.fallen.front() = {.key = 101, .frame = 0x405, .x = 64, .y = 32, .cell = {.x = 2, .y = 1}};
    battle.fallen.at(1) = {.key = 102, .frame = 0x401, .x = 128, .y = 96, .cell = {.x = 4, .y = 3}};
    battle.loss_order.front() = 1;
    battle.loss_order.at(1) = 0;

    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    constexpr std::string_view tail{"\x02\0\0\0"
                                    "\x04\0\x03\0\x80\0\x60\0\x66\0\0\0\x01\x04"
                                    "\x02\0\x01\0\x40\0\x20\0\x65\0\0\0\x05\x04",
                                    32};
    CHECK(read("0.dat").ends_with(tail));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_PreserveNegativeWreckCoordinates", "[io][save][fallen]")
{
    auto & battle = *game->session.battle;
    battle.fallen_count = 1;
    battle.recorded_count = 1;
    battle.fallen.front() = {.key = 100, .frame = 0x404, .x = 64, .y = -32, .cell = {.x = 2, .y = -1}};

    REQUIRE(saveSlot(game.get(), 0, "Battle"));
    constexpr std::string_view record{"\x02\0\xff\xff\x40\0\xe0\xff\x64\0\0\0\x04\x04", 14};
    CHECK(read("0.dat").ends_with(record));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_PreservePreviousAutosave_If_LossIsUnrecorded", "[io][save][fallen]")
{
    write("0.dat", "previous");
    game->session.battle->fallen_count = 1;

    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
