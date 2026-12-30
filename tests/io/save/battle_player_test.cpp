#include "fl/battle/army.hpp"
#include "fl/io/save.hpp"
#include "support/edited_battle.hpp"
#include "support/tactical_save.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace
{

using test_support::EditedBattle;
using test_support::TacticalSave;
using std::literals::string_view_literals::operator""sv;

struct HotseatSave : TacticalSave
{
    HotseatSave()
    {
        session.armies.at(1).human = true;
        session.armies.at(1).roster.mask = 8;
    }

    [[nodiscard]] std::string savedCompany() const
    {
        REQUIRE(store());
        const auto data = read("0.dat");
        // The last company has one detachment with two unextended units.
        constexpr size_t headerBytes = 34;
        constexpr size_t followingBytes = 42 + (2 * 56) + 24;
        REQUIRE(data.size() >= headerBytes + followingBytes);
        return data.substr(data.size() - followingBytes - headerBytes, headerBytes);
    }
};

} // namespace

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_WriteTwoAsPlayerCount", "[io][save][tactical]")
{
    REQUIRE(store());
    CHECK(read("0.dat").substr(6527, 4) == "\x02\0\0\0"sv);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepComputerCompaniesContiguous_If_RosterMaskHasGaps", "[io][save][tactical]")
{
    session.armies.at(1).roster.mask = 8;
    CHECK(players().substr(128, 8) == "\x01\0\0\0\0\0\0\0"sv);
}

TEST_CASE_METHOD(HotseatSave, "SaveSlot_Should_UseOriginalCompanySlotForSecondHotseatPlayer", "[io][save][tactical]")
{
    session.armies.at(1).company.front() = 3;
    const std::string fourthCompany = std::string{"\x01\0\0\0\x03", 5} + std::string(29, '\0');
    CHECK(savedCompany() == fourthCompany);
}

TEST_CASE_METHOD(HotseatSave, "SaveSlot_Should_CompactSecondHotseatCompany_If_BattleWasRestored", "[io][save][tactical]")
{
    session.restored = true;
    CHECK(savedCompany() == '\x01' + std::string(33, '\0'));
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_WriteCompaniesInCompanySlotOrder_If_CardsAreReversed", "[io][save][tactical]")
{
    splitDetachments();
    session.armies.at(1).companies = 2;
    session.armies.at(1).company.front() = 1;
    CHECK(players().at(128 + 34 + 42 + 50) == 7);
}

TEST_CASE_METHOD(TacticalSave, "SaveSlot_Should_KeepEmptyCompanyBetweenOccupiedCompanies", "[io][save][tactical]")
{
    splitDetachments();
    session.armies.at(1).companies = 3;
    session.armies.at(1).company.at(1) = 2;
    CHECK(players().substr(128 + 34 + 42 + 56, 8) == "\0\0\0\0\x01\0\0\0"sv);
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectBattleOutsideArmyLimits", "[io][save][tactical]")
{
    const size_t armies = GENERATE(1, 5);
    CAPTURE(armies);
    checkDamage([armies](auto & battle) { battle.players.resize(armies); }, "armies");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectHandoverToMissingArmy", "[io][save][tactical]")
{
    game->session.battle->activity.handOver();
    checkDamage([](auto & battle) { battle.battle.currentPlayer = 2; }, "current player 2");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectArmyWithNoDetachments", "[io][save][tactical]")
{
    game->session.battle->noSelection = true;
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.front().companies.front();
            company.company.detachments = 0;
            company.detachments.clear();
        },
        "army 1: no detachments");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectNegativeMoraleScore", "[io][save][tactical]")
{
    checkDamage([](auto & battle) { battle.players.back().player.moraleScore = -1; }, "army 2: morale score -1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectDetachmentMovedIntoAnotherCompany", "[io][save][tactical]")
{
    auto & army = game->session.armies.front();
    army.companies = 2;
    army.roster.mask = 3;
    const auto loaded = loadEdited(
        [](auto & saved)
        {
            auto & companies = saved.players.front()->companies;
            std::swap(companies.front(), companies.back());
        });
    checkFailure(loaded, "company 2 instead of 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectRepeatedDetachmentSlotInComputerCompany", "[io][save][tactical]")
{
    auto & session = game->session;
    session.armyType = army_type::ork;
    session.armies.at(1).human = false;
    session.armies.at(1).resourcePoints = 1000;
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.back().companies.front();
            company.company.detachments = 2;
            auto & copy = company.detachments.emplace_back(company.detachments.front());
            copy.units.front().unit.id = 29;
        },
        "army 2, detachment 2: detachment 123 in detachment slot 1");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_RejectBattleMissingLastHumanDetachment", "[io][save][tactical]")
{
    addActiveAirStrike();
    checkDamage(
        [](auto & battle)
        {
            auto & company = battle.players.front().companies.front();
            company.company.detachments = 1;
            company.detachments.pop_back();
            battle.selection = {};
        },
        "only 1 of its detachments");
}

TEST_CASE_METHOD(EditedBattle, "LoadSlot_Should_LimitMoraleScoreToDeployedStrength", "[io][save][tactical]")
{
    REQUIRE(load([](auto & battle) { battle.players.front().player.moraleScore = 101; }));
    CHECK(game->session.armies.front().moraleScore == 100);
}
