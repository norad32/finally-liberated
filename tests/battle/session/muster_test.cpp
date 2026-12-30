#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/region.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/session.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <memory>

namespace
{

struct RegionalArmy
{
    std::unique_ptr<Game> game = std::make_unique<Game>();
    UnitType tank{.cost = 100, .flags = unit_type_flag::vehicle};
    DetachmentCard card{.key = 101, .cost = 100, .count = 1, .unitTypes = {&tank}};
    Regiment enemy{};
    std::array<int, map_limits::detachmentSlots> indices{};

    RegionalArmy()
    {
        game->catalogue.detachmentCards = &card;
        game->catalogue.detachmentCardCount = 1;
        game->session.difficulty = 100;
        game->session.scenario = 0x1200;
        enemy.keys.front() = card.key;
        enemy.strength.front() = 1;
        enemy.strips.front().front() = {.x = 64, .y = 32, .facing = 6};
        enemy.detachmentCount = 1;
        enemy.companies = 1;
    }

    void prepareMap()
    {
        auto & session = game->session;
        session.map.width = 70;
        session.map.height = 78;
        session.map.tiles.allocate(size_t{70} * 78);
        REQUIRE(session.map.tiles);
        session.armies.front().cards.front() = &card;
    }
};

} // namespace

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_KeepSpendingBelowTheQuickBattleLimit", "[battle][session]")
{
    game->session.flags = session_flag::quickBattle;
    card.cost = GENERATE(249, 250, 251);
    CAPTURE(card.cost);
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == (card.cost == 249 ? 1 : 0));
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_UseTheCampaignMinimumForEachDifficulty", "[battle][session]")
{
    struct Tier
    {
        int difficulty;
        int limit;
    };
    const auto tier = GENERATE(Tier{99, 247}, Tier{100, 500}, Tier{101, 757});
    CAPTURE(tier.difficulty);
    game->session.difficulty = tier.difficulty;
    card.cost = tier.limit - 1;
    REQUIRE(deploymentCards(game.get(), &enemy, 0, indices) == 1);
    card.cost = tier.limit;
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_DoubleTheMinimumAtTheFortress", "[battle][session]")
{
    game->session.enemyRegion = 35;
    card.cost = 999;
    REQUIRE(deploymentCards(game.get(), &enemy, 0, indices) == 1);
    card.cost = 1000;
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_UseTheOfferedBudgetAboveTheMinimum", "[battle][session]")
{
    card.cost = 500;
    CHECK(deploymentCards(game.get(), &enemy, 501, indices) == 1);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_ReuseTheStripAfterAnEmptySlot", "[battle][session]")
{
    enemy.detachmentCount = 2;
    enemy.keys.front() = -1;
    enemy.keys.at(1) = card.key;
    enemy.strength.at(1) = 1;
    enemy.strips.at(1).front().y = -2;
    REQUIRE(deploymentCards(game.get(), &enemy, 0, indices) == 1);
    CHECK(indices.front() == 1);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_RejectAnUnknownDetachment", "[battle][session]")
{
    enemy.keys.front() = 102;
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_RejectTheWrongNumberOfUnits", "[battle][session]")
{
    enemy.strength.front() = 2;
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeploymentCards_Should_SkipStripsStartingOutsideTheMap", "[battle][session]")
{
    enemy.strips.front().front() = GENERATE(Position{-1, 0, 0}, Position{0, -1, 0});
    CHECK(deploymentCards(game.get(), &enemy, 0, indices) == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_UseTheRegionalDefendersStartingTile", "[battle][session]")
{
    prepareMap();
    auto & session = game->session;
    REQUIRE(deployArmies(game.get(), &enemy));
    REQUIRE(session.count == 2);
    const auto & defender = session.units.at(1);
    REQUIRE(defender.armyIndex == 1);
    CHECK(defender.position.x == 64);
    CHECK(defender.position.y == 32);
    CHECK(defender.position.facing == 6);
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_RejectInvalidCampaignPositions", "[battle][session]")
{
    prepareMap();
    game->session.campaignRegimentCount = 1;
    game->session.armies.front().roster.live.front() = regiment_record::unitBit(0);
    const auto position = GENERATE(Position{70, 32, 6}, Position{64, 78, 6}, Position{64, 32, 8}, Position{64, 74, 6});
    CAPTURE(position.x, position.y, position.facing);
    enemy.strips.front().front() = position;
    CHECK_FALSE(deployArmies(game.get(), &enemy));
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_GiveThePlayerTheDefendingArmyOnACounterattack", "[battle][session]")
{
    prepareMap();
    auto & session = game->session;
    session.flags = session_flag::defence;
    session.campaignRegimentCount = 1;
    auto & defenders = session.campaignRegiments.front();
    defenders.cards.front() = &card;
    defenders.roster.live.front() = regiment_record::unitBit(0);
    REQUIRE(deployArmies(game.get(), &enemy));
    CHECK(session.viewer == 1);
    CHECK(isHuman(session, 1));
    CHECK_FALSE(isHuman(session, 0));
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_RejectACounterattackWithoutDefenders", "[battle][session]")
{
    prepareMap();
    game->session.flags = session_flag::defence;
    CHECK_FALSE(deployArmies(game.get(), &enemy));
}

TEST_CASE_METHOD(RegionalArmy, "PrepareArmies_Should_RejectAnUnknownComputerArmy", "[battle][session]")
{
    game->session.armies.at(1).armyType = 99;
    CHECK_FALSE(prepareArmies(*game, 1));
}
