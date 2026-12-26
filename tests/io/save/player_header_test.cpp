#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;

struct PlayerSave : test_support::BattleSave
{
    [[nodiscard]] std::string savedPlayers() const
    {
        REQUIRE(saveSlot(game.get(), 0, "Battle"));
        const auto data = read("0.dat");
        // With no companies, both 64-byte player headers immediately precede
        // the 24-byte selection and empty field and casualty lists.
        REQUIRE(data.size() >= 152);
        return data.substr(data.size() - 152, 128);
    }
};

} // namespace

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkOpponentAsComputer_If_PlayingAlone", "[io][save][player]")
{
    CHECK(savedPlayers().substr(64 + 20, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkSecondPlayerAsHuman_If_Hotseat", "[io][save][player]")
{
    game->session.armies.at(1).human = true;
    CHECK(savedPlayers().substr(64 + 20, 4) == "\0\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepFirstRosterBudget_If_Hotseat", "[io][save][player]")
{
    auto & session = game->session;
    session.armies.at(1).human = true;
    session.budget = 790;
    session.armies.front().roster.budget = 635;
    session.armies.at(1).roster.budget = 790;

    CHECK(savedPlayers().substr(36, 4) == "\x7b\x02\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepComputerBudget_If_QuickBattle", "[io][save][player]")
{
    game->session.budget = 635;
    game->session.armies.at(1).budget = 1500;
    CHECK(savedPlayers().substr(64 + 36, 4) == "\xdc\x05\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_WriteOpponentScoreSeparatelyFromBudget", "[io][save][player]")
{
    game->session.armies.front().points = 315;
    game->session.armies.at(1).budget = 1000;
    game->session.armies.at(1).points = 940;
    CHECK(savedPlayers().substr(64 + 44, 4) == "\xac\x03\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_PreserveBytesAfterCommanderName", "[io][save][player]")
{
    game->session.armies.front().commander = {'A', 'd', 'a', '\0', 'X', 'Y'};
    CHECK(savedPlayers().substr(48, 16) == "Ada\0XY\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkFirstPlayerAsComputer_If_HumanPlaysSecond", "[io][save][player]")
{
    game->session.owner = 1;
    setOnlyHuman(game->session, 1);
    CHECK(savedPlayers().substr(20, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepComputerBudget_If_HumanPlaysSecond", "[io][save][player]")
{
    game->session.owner = 1;
    setOnlyHuman(game->session, 1);
    game->session.budget = 635;
    game->session.armies.front().budget = 1500;
    CHECK(savedPlayers().substr(36, 4) == "\xdc\x05\0\0"sv);
}
