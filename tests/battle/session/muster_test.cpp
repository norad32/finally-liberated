#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/regiment_record.hpp"
#include "fl/session.hpp"
#include "support/private_directory.hpp"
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

    void quickBattle()
    {
        prepareMap();
        auto & session = game->session;
        session.flags = session_flag::quickBattle;
        session.regions.front().enemy = enemy;
        session.armies.at(1).resourcePoints = 500;
        game->nextUnitId = 31;
    }

    void blockEdge(int first) const
    {
        for (int x = first; x < first + 15; x++)
        {
            for (int y = 0; y < 70; y++)
            {
                auto & map = game->session.map;
                map.tiles.at(tileIndex(map, x, y)).sealed = true;
            }
        }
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

TEST_CASE_METHOD(RegionalArmy,
                 "DeploymentCards_Should_UseTheOfferedResourcePoints_If_TheyExceedTheMinimum",
                 "[battle][session]")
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
    const auto position =
        GENERATE(Position{70, 32, 6}, Position{64, 78, 6}, Position{64, 32, 8}, Position{64, 74, 6}, Position{0, 32, 8});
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

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_AllowAParkedSecondUnitInACampaignStrip", "[battle][session]")
{
    prepareMap();
    auto & session = game->session;
    session.campaignRegimentCount = 1;
    session.armies.front().roster.live.front() = regiment_record::unitBit(0);
    card.count = 2;
    card.unitTypes.at(1) = &tank;
    enemy.strength.front() = 2;
    const int facing = GENERATE(0, 1);
    CAPTURE(facing);
    enemy.strips.front().at(1) = {.x = 0, .y = -2, .facing = facing};
    if (facing != 0)
    {
        CHECK_FALSE(deployArmies(game.get(), &enemy));
        return;
    }
    REQUIRE(deployArmies(game.get(), &enemy));
    CHECK(session.units.at(session.count - 1).position.y == -2);
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_IncludeTheLastDetachmentOfAFullRegiment", "[battle][session]")
{
    const bool defence = GENERATE(false, true);
    CAPTURE(defence);
    prepareMap();
    auto & session = game->session;
    session.campaignRegimentCount = 1;
    session.flags = defence ? session_flag::defence : 0;
    session.campaignRegiments.front().cards.fill(&card);
    session.campaignRegiments.front().roster.live.fill(regiment_record::unitBit(0));
    session.armies.front().cards.fill(&card);
    session.armies.front().roster.live.fill(regiment_record::unitBit(0));
    REQUIRE(deployArmies(game.get(), &enemy));
    REQUIRE(session.count == 17);
    const Unit & last = session.units.at(defence ? 16 : 15);
    CHECK(last.detachment == 15);
    CHECK(last.armyIndex == (defence ? 1 : 0));
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_RejectACounterattackWithNoAttackingArmy", "[battle][session]")
{
    prepareMap();
    game->session.flags = session_flag::defence;
    enemy.detachmentCount = 0;
    CHECK_FALSE(deployArmies(game.get(), &enemy));
    CHECK(game->session.count == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_RejectABlockedAttackingEdge", "[battle][session]")
{
    const bool defence = GENERATE(false, true);
    CAPTURE(defence);
    prepareMap();
    game->session.flags = defence ? session_flag::defence : 0;
    blockEdge(0);
    CHECK_FALSE(deployArmies(game.get(), &enemy));
    CHECK(game->session.placementProgress == 0);
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_UseTheDefendingEdgeOnlyForMobileDefenders", "[battle][session]")
{
    const bool mobile = GENERATE(false, true);
    CAPTURE(mobile);
    prepareMap();
    auto & session = game->session;
    session.regions.front().mobileKind = mobile ? regiment_record::mobile : 0;
    enemy.strips.front().front() = {.x = 25, .y = 32, .facing = 6};
    REQUIRE(deployArmies(game.get(), &enemy));
    REQUIRE(session.count == 2);
    CHECK((session.units.at(1).position.x >= 55) == mobile);
    CHECK(session.deploymentAreas.contains(10, 32));
    CHECK_FALSE(session.deploymentAreas.contains(60, 32));
}

TEST_CASE_METHOD(RegionalArmy, "DeployArmies_Should_RejectBlockedMobileAndCounterattackDefenders", "[battle][session]")
{
    const bool defence = GENERATE(false, true);
    CAPTURE(defence);
    prepareMap();
    auto & session = game->session;
    if (defence)
    {
        session.flags = session_flag::defence;
        session.campaignRegimentCount = 1;
        session.campaignRegiments.front().cards.front() = &card;
        session.campaignRegiments.front().roster.live.front() = regiment_record::unitBit(0);
    }
    else
    {
        session.regions.front().mobileKind = regiment_record::mobile;
    }
    blockEdge(55);
    CHECK_FALSE(deployArmies(game.get(), &enemy));
    CHECK(session.count == 2);
}

TEST_CASE_METHOD(RegionalArmy, "MusterAi_Should_AllocateConsecutiveIdsOnlyToNewUnits", "[battle][session]")
{
    quickBattle();
    auto & session = game->session;
    session.count = 1;
    session.units.front().unitType = &tank;
    session.units.front().id = UnitId{17};
    card.count = 2;
    card.unitTypes.at(1) = &tank;
    session.regions.front().enemy.strength.front() = 2;
    REQUIRE(musterAi(game.get(), 1));
    REQUIRE(session.count == 3);
    CHECK(session.units.front().id == UnitId{17});
    CHECK(session.units.at(1).id == UnitId{31});
    CHECK(session.units.at(2).id == UnitId{32});
    CHECK(game->nextUnitId == 33);
}

TEST_CASE_METHOD(RegionalArmy, "MusterAi_Should_LeaveIdsUnspent_If_DeploymentFails", "[battle][session]")
{
    quickBattle();
    blockEdge(55);
    CHECK_FALSE(musterAi(game.get(), 1));
    CHECK(game->nextUnitId == 31);
}

TEST_CASE_METHOD(RegionalArmy, "MusterAi_Should_RequireAnImperialEquivalentForTheOnlyRegionalCard", "[battle][session]")
{
    const bool available = GENERATE(false, true);
    CAPTURE(available);
    quickBattle();
    auto & session = game->session;
    session.armies.at(1).armyType = army_type::imperial;
    session.regions.front().enemy.keys.front() = 13159;
    if (available)
    {
        card.key = 11100;
    }
    CHECK(musterAi(game.get(), 1) == available);
    CHECK(session.count == (available ? 1 : 0));
}

TEST_CASE_METHOD(RegionalArmy, "PrepareArmies_Should_StopAtTheNextHumanBeforeOpeningTheArmyEditor", "[battle][session]")
{
    const test_support::PrivateDirectory directory;
    game->root = directory.root.c_str();
    quickBattle();
    game->session.armies.at(1).human = true;
    REQUIRE_FALSE(prepareArmies(*game, 1));
    CHECK(game->session.viewer == 1);
    CHECK(game->setup.resourcePoints.at(1) == 500);
    CHECK(game->session.count == 0);
}

TEST_CASE_METHOD(RegionalArmy, "PrepareArmies_Should_RequireTheHumanDeploymentBeforeOpeningTheBattle", "[battle][session]")
{
    quickBattle();
    auto & session = game->session;
    session.viewer = 1;
    session.count = 1;
    session.units.front().unitType = &tank;
    session.units.front().position = {.x = 5, .y = 5};
    CHECK_FALSE(prepareArmies(*game, 1));
    REQUIRE(session.count == 2);
    CHECK(session.viewer == 0);
    CHECK_FALSE(session.battle);
}
