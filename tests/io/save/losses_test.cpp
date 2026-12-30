#include "fl/battle/board.hpp"
#include "fl/game.hpp"
#include "fl/io/save.hpp"
#include "fl/io/save/battle_file.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include "support/infantry_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <string_view>

using test_support::BattleSave;

namespace
{

struct SavedWreck : test_support::EditedBattle
{
    save_io::battle_file::LossRecord wreck{.column = 4, .row = 3, .x = 128, .y = 96, .unitType = 1, .frame = board::wreck};

    void checkDropped() const
    {
        const auto repairs = load([this](auto & battle) { battle.losses.push_back(wreck); });
        REQUIRE(repairs);
        CHECK(*repairs == Repairs{"no wreck of unit type 1 at 4, 3"});
        CHECK(game->session.battle->lossCount == 0);
    }
};

} // namespace

TEST_CASE_METHOD(test_support::InfantryBattle, "LoadSlot_Should_KeepEntrenchedPoseOfLostSquadMember", "[io][save][losses]")
{
    constexpr auto pose = board::entrenched | board::wreck;
    REQUIRE(load([](auto & battle)
                 { battle.losses.push_back({.column = 4, .row = 3, .x = 128, .y = 96, .unitType = 1, .frame = pose}); }));
    REQUIRE(game->session.battle->lossCount == 1);
    CHECK(game->session.battle->losses.front().frame == pose);
}

TEST_CASE_METHOD(SavedWreck, "LoadSlot_Should_RemoveEntrenchmentFromVehicleWreck", "[io][save][losses]")
{
    wreck.frame = board::entrenched | board::wreck;
    REQUIRE(load([this](auto & battle) { battle.losses.push_back(wreck); }));
    REQUIRE(game->session.battle->lossCount == 1);
    CHECK(game->session.battle->losses.front().frame == board::wreck);
}

TEST_CASE_METHOD(SavedWreck, "LoadSlot_Should_DropLossWithStandingFrame", "[io][save][losses]")
{
    wreck.frame = board::standing(2);
    checkDropped();
}

TEST_CASE_METHOD(SavedWreck, "LoadSlot_Should_DropWreckBeyondHorizontalPixelLimit", "[io][save][losses]")
{
    wreck.x = UINT16_MAX;
    checkDropped();
}

TEST_CASE_METHOD(SavedWreck, "LoadSlot_Should_DropWreckBeyondVerticalPixelLimits", "[io][save][losses]")
{
    wreck.y = GENERATE(-129, 4096);
    checkDropped();
}

TEST_CASE_METHOD(SavedWreck, "LoadSlot_Should_KeepOnlyWrecksThatFitInTheBattle", "[io][save][losses]")
{
    const auto repairs = load([this](auto & battle) { battle.losses.resize(game_limits::maxLosses + 1, wreck); });
    REQUIRE(repairs);
    CHECK(*repairs == Repairs{"no wreck of unit type 1 at 4, 3"});
    CHECK(game->session.battle->recordedCount == game_limits::maxLosses);
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_WriteLossesInRecordedOrder", "[io][save][losses]")
{
    auto & battle = *game->session.battle;
    battle.lossCount = 2;
    battle.recordedCount = 2;
    battle.losses.front() = {.key = 101, .frame = 0x405, .x = 64, .y = 32, .tile = {.x = 2, .y = 1}};
    battle.losses.at(1) = {.key = 102, .frame = 0x401, .x = 128, .y = 96, .tile = {.x = 4, .y = 3}};
    battle.lossOrder.front() = 1;
    battle.lossOrder.at(1) = 0;

    REQUIRE(store());
    constexpr std::string_view tail{"\x02\0\0\0"
                                    "\x04\0\x03\0\x80\0\x60\0\x66\0\0\0\x01\x04"
                                    "\x02\0\x01\0\x40\0\x20\0\x65\0\0\0\x05\x04",
                                    32};
    CHECK(read("0.dat").ends_with(tail));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_PreserveNegativeWreckCoordinates", "[io][save][losses]")
{
    auto & battle = *game->session.battle;
    battle.lossCount = 1;
    battle.recordedCount = 1;
    battle.losses.front() = {.key = 100, .frame = 0x404, .x = 64, .y = -32, .tile = {.x = 2, .y = -1}};

    REQUIRE(store());
    constexpr std::string_view record{"\x02\0\xff\xff\x40\0\xe0\xff\x64\0\0\0\x04\x04", 14};
    CHECK(read("0.dat").ends_with(record));
}

TEST_CASE_METHOD(BattleSave, "SaveSlot_Should_PreservePreviousAutosave_If_LossIsUnrecorded", "[io][save][losses]")
{
    write("0.dat", "previous");
    game->session.battle->lossCount = 1;

    REQUIRE_FALSE(saveSlot(game.get(), 0, "Battle"));
    CHECK(read("0.dat") == "previous");
}
