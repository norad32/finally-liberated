#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "support/battle_save.hpp"
#include "support/edited_battle.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <string>
#include <string_view>

namespace
{

using std::literals::string_view_literals::operator""sv;
using test_support::EditedBattle;

struct PlayerSave : test_support::BattleSave
{
    [[nodiscard]] std::string savedPlayers() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // With no companies, both 64-byte player headers immediately precede
        // the 24-byte selection and empty field and loss lists.
        REQUIRE(data.size() >= 152);
        return data.substr(data.size() - 152, 128);
    }
};

} // namespace

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectCompanyCountDifferentFromRoster", "[io][save][player]")
{
    const unsigned count = GENERATE(0U, 2U, 5U);
    checkDamage(
        [count](auto & battle)
        {
            auto & army = battle.players.back();
            army.player.companies = count;
            army.companies.resize(count);
        },
        "army 2: companies");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectWrongArmyNumber", "[io][save][player]")
{
    checkDamage([](auto & battle) { battle.players.back().player.armyIndex = 0; }, "army 2: army number 0 instead of 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectComputerControllerForHumanArmy", "[io][save][player]")
{
    checkDamage([](auto & battle) { battle.players.front().player.controller = 1; }, "army 1: controller 1 instead of 0");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectUnknownArmyType", "[io][save][player]")
{
    checkDamage([](auto & battle) { battle.players.front().player.armyType = -1; }, "army 1: army type -1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectLastHumanArmyDifferentFromSaveSlotHeader", "[io][save][player]")
{
    const auto loaded = loadEdited([](auto & saved) { saved.saveSlotRecord.armyType = army_type::ork; });
    checkFailure(loaded, "army 2: army type");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_KeepOpposingArmiesOnDifferentSides", "[io][save][player]")
{
    checkDamage([](auto & battle) { battle.players.front().player.armyType = army_type::imperial; }, "army 2: army type");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_LimitResourcePointsOfFirstHotseatPlayer", "[io][save][player]")
{
    const int resourcePoints = GENERATE(-1, 8001);
    const auto repairs =
        load([resourcePoints](auto & battle) { battle.players.front().player.resourcePoints = resourcePoints; });
    REQUIRE(repairs);
    CHECK(game->session.armies.front().roster.resourcePoints == (resourcePoints < 0 ? 0 : 8000));
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkOpponentAsAi_If_PlayingAlone", "[io][save][player]")
{
    CHECK(savedPlayers().substr(64 + 20, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkSecondPlayerAsHuman_If_Hotseat", "[io][save][player]")
{
    game->session.armies.at(1).human = true;
    CHECK(savedPlayers().substr(64 + 20, 4) == "\0\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepFirstRosterResourcePoints_If_Hotseat", "[io][save][player]")
{
    auto & session = game->session;
    session.armies.at(1).human = true;
    session.resourcePoints = 790;
    session.armies.front().roster.resourcePoints = 635;
    session.armies.at(1).roster.resourcePoints = 790;

    CHECK(savedPlayers().substr(36, 4) == "\x7b\x02\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepComputerResourcePoints_If_QuickBattle", "[io][save][player]")
{
    game->session.resourcePoints = 635;
    game->session.armies.at(1).resourcePoints = 1500;
    CHECK(savedPlayers().substr(64 + 36, 4) == "\xdc\x05\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_WriteOpponentScoreSeparatelyFromResourcePoints", "[io][save][player]")
{
    game->session.armies.front().moraleScore = 315;
    game->session.armies.at(1).resourcePoints = 1000;
    game->session.armies.at(1).moraleScore = 940;
    CHECK(savedPlayers().substr(64 + 44, 4) == "\xac\x03\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_PreserveBytesAfterArmyLeaderName", "[io][save][player]")
{
    game->session.armies.front().armyLeader = {'A', 'd', 'a', '\0', 'X', 'Y'};
    CHECK(savedPlayers().substr(48, 16) == "Ada\0XY\0\0\0\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_MarkFirstPlayerAsAi_If_HumanPlaysSecond", "[io][save][player]")
{
    game->session.viewer = 1;
    setOnlyHuman(game->session, 1);
    CHECK(savedPlayers().substr(20, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(PlayerSave, "SaveSlot_Should_KeepComputerResourcePoints_If_HumanPlaysSecond", "[io][save][player]")
{
    game->session.viewer = 1;
    setOnlyHuman(game->session, 1);
    game->session.resourcePoints = 635;
    game->session.armies.front().resourcePoints = 1500;
    CHECK(savedPlayers().substr(36, 4) == "\xdc\x05\0\0"sv);
}
