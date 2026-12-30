#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/runtime.hpp"
#include "support/deployment.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <utility>

using test_support::Deployment;
using test_support::Muster;

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_MarkOnlyBuildingsInTheDeploymentArea", "[battle][deployment]")
{
    const int row = GENERATE(5, 35);
    CAPTURE(row);
    session->scenario = flankAttack;
    constexpr std::array<uint8_t, 8> footprint{0, 0, 0, 0, 2, 0, 0, 0};
    auto & map = session->map;
    map.objects.allocate(1);
    REQUIRE(map.objects);
    map.buildings = 1;
    Building & tower = map.objects.at(0);
    tower.x = 60;
    tower.y = static_cast<int16_t>(row);
    tower.flags = 12;
    tower.footprint = {.p = footprint.data(), .left = footprint.size()};
    REQUIRE(deployArmy(*session, 0));
    CHECK(tower.flags == (row == 5 ? 8 : 4));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_StopReadingTheFootprintAtTheFirstLowPart", "[battle][deployment]")
{
    const auto height = GENERATE(as<uint8_t>{}, 0, 1, 2, 3);
    CAPTURE(height);
    session->scenario = flankAttack;
    const std::array<uint8_t, 16> footprint{2, 0, 0, 0, height, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0};
    auto & map = session->map;
    map.objects.allocate(1);
    REQUIRE(map.objects);
    map.buildings = 1;
    Building & tower = map.objects.at(0);
    tower.x = 68;
    tower.y = 5;
    tower.footprint = {.p = footprint.data(), .left = footprint.size()};
    REQUIRE(deployArmy(*session, 0));
    CHECK(tower.flags == (height < 2 ? 0 : 8));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_FaceUnitAlongItsDeploymentArea_If_HomeEdgeIsBlocked", "[battle][deployment]")
{
    session->scenario = flankAttack;
    blockHomeEdge();
    REQUIRE(deployArmy(*session, 0));
    const auto & position = session->units.front().position;
    REQUIRE(position.x >= 50);
    CHECK(board::facing(position.facing) == (position.y < 10 ? 4 : 0));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_LeaveFlankUnshaded_If_PlayerLeadsFlankAttack", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployArmy(*session, 0));
    CHECK_FALSE(tile(60, 5).outside);
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_ShadeGapBetweenDeploymentAreas", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployArmy(*session, 0));
    CHECK(tile(60, 35).outside);
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_KeepSecondAllyInItsStrip", "[battle][deployment]")
{
    session->scenario = 0x1200;
    session->armyCount = 3;
    session->armies.front().armyType = session->armies.at(2).armyType = army_type::imperial;
    session->armies.at(1).armyType = army_type::ork;
    session->armies.at(2).cards.front() = &card;
    session->units.front().armyIndex = 2;

    // Cover makes every tile worth defending.
    for (Tile & tile : session->map.tiles.view())
    {
        tile.terrain = board::difficultTerrain;
    }

    REQUIRE(deployArmy(*session, 2));
    CHECK(session->units.front().position.y >= 35);
}

TEST_CASE_METHOD(Muster, "DeployArmy_Should_RespectFlankLimits", "[battle][deployment]")
{
    session->scenario = flankAttack;
    enlist(8, 10);
    REQUIRE(deployArmy(*session, 0));
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "DeployArmy_Should_UseHomeEdge_If_UnitExceedsEveryLimit", "[battle][deployment]")
{
    session->scenario = relief;
    enlist(1, 100);
    session->units.front().armyIndex = 1;
    session->armies.at(1).cards.front() = &card;
    REQUIRE(deployArmy(*session, 1));
    CHECK(session->units.front().position.x >= 55);
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_KeepAlliesOnTheNorthernEdgeInSeparateColumns", "[battle][deployment]")
{
    const int player = GENERATE(0, 2);
    CAPTURE(player);
    session->scenario = 0x1300;
    session->armyCount = 3;
    session->armies.at(2).armyType = army_type::imperial;
    session->armies.at(player).cards.front() = &card;
    session->units.front().armyIndex = player;
    std::ranges::fill(session->map.tiles.view(), Tile{.terrain = board::difficultTerrain});
    REQUIRE(deployArmy(*session, player));
    const Position placed = session->units.front().position;
    CHECK(placed.y < 15);
    CHECK(placed.x >= (player == 0 ? 0 : 35));
    CHECK(placed.x <= (player == 0 ? 33 : 68));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_RaiseFlyersOnlyAboveObstaclesHigherThanCruiseAltitude", "[battle][deployment]")
{
    const auto height = GENERATE(as<uint8_t>{}, 32, 48, 64);
    CAPTURE(height);
    session->scenario = 0x1200;
    infantry.flags = unit_type_flag::flyer;
    Unit & flyer = session->units.front();
    flyer.flags = unit_flag::flyer;
    std::ranges::fill(session->map.tiles.view(), Tile{.feature = 0xf0});
    tile(0, 0).feature = 16;
    tile(14, 35) = {.terrain = board::difficultTerrain, .feature = height};
    REQUIRE(deployArmy(*session, 0));
    REQUIRE(sameTile(flyer.position, Position{14, 35}));
    CHECK(flyer.altitude == (height > 48 ? 96 : 48));
    CHECK(flyer.flightFloor == (height > 48 ? 64 : 16));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_EntrenchComputerInfantryOnlyOnSuitableGround", "[battle][deployment]")
{
    const auto terrain = GENERATE(board::openTerrain, board::roadTerrain, board::buildingTerrain, board::difficultTerrain);
    const bool city = GENERATE(false, true);
    CAPTURE(terrain, city);
    session->map.city = city;
    session->armies.front().human = false;
    session->units.front().flags = unit_flag::squad;
    std::ranges::fill(session->map.tiles.view(), Tile{.terrain = static_cast<uint8_t>(terrain)});
    REQUIRE(deployArmy(*session, 0));
    CHECK(session->units.front().entrenched == (!city && terrain != board::roadTerrain && terrain != board::buildingTerrain));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_RollVariableMovementOnlyForAReadyDefender", "[battle][deployment]")
{
    const bool playByDetachment = GENERATE(false, true);
    CAPTURE(playByDetachment);
    Random random{};
    infantry.flags = unit_type_flag::vehicle | unit_type_flag::variableMovementRate;
    infantry.halfMovementRate = 5;
    session->armies.at(1).cards.front() = &card;
    session->units.front().armyIndex = 1;
    REQUIRE(deployArmy(*session, 1, &random, playByDetachment));
    CHECK(session->units.front().movementPoints == (playByDetachment ? 11 : 10));
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_LeaveParkedStrikeCraftInReserve", "[battle][deployment]")
{
    infantry.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft;
    session->units.front().flags = unit_flag::flyer | unit_flag::strikeCraft | unit_flag::destroyed;
    session->armies.front().detachmentFlags.front() = detachment_flag::parked;
    REQUIRE(deployArmy(*session, 0));
    CHECK(session->units.front().position.y == -2);
    CHECK(session->placementProgress == 0);
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_KeepThePositionOfAnAlreadyDeployedUnit", "[battle][deployment]")
{
    session->scenario = 0x1200;
    Unit & unit = session->units.front();
    unit.position = {.x = 6, .y = 15};
    unit.flags |= unit_flag::done;
    REQUIRE(deployArmy(*session, 0));
    CHECK(sameTile(unit.position, Position{6, 15}));
    CHECK(session->placementProgress == 0);
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_UseTheLastColumn_If_ItIsTheOnlyFreeTile", "[battle][deployment]")
{
    session->scenario = 0x1200;
    session->units.front().armyIndex = 1;
    session->armies.at(1).cards.front() = &card;
    std::ranges::fill(session->map.tiles.view(), Tile{.sealed = true});
    tile(69, 35).sealed = false;
    REQUIRE(deployArmy(*session, 1));
    CHECK(sameTile(session->units.front().position, Position{69, 35}));
}

TEST_CASE_METHOD(Muster, "DeployArmy_Should_GiveTheFirstObjectiveToTheCheapestDetachment", "[battle][deployment]")
{
    const auto cost = GENERATE(as<int16_t>{}, 99, 100, 101);
    CAPTURE(cost);
    session->flags = session_flag::quickBattle;
    enlist(2, 50);
    const DetachmentCard other{.cost = cost, .count = 1, .unitTypes = {&heavy}};
    session->armies.front().cards.at(1) = &other;
    session->units.at(1).detachment = 1;
    session->units.at(1).unitType = &heavy;
    REQUIRE(deployArmy(*session, 0));
    REQUIRE(session->quickBattleRegion.objectiveCount == 1);
    const Position first = session->units.at(cost < 100 ? 1 : 0).position;
    const auto & marker = session->quickBattleRegion.objectives.front();
    CHECK(std::cmp_equal(marker.front(), first.x));
    CHECK(std::cmp_equal(marker.back(), first.y));
}

TEST_CASE_METHOD(Muster, "DeployArmy_Should_AddASecondObjectiveAtThreeThousandPoints", "[battle][deployment]")
{
    const int morale = GENERATE(999, 1000, 1001, 2999, 3000, 3001);
    CAPTURE(morale);
    session->flags = session_flag::quickBattle;
    enlist(3, 10);
    Army & army = session->armies.front();
    army.moraleScore = morale;
    army.cards.at(1) = &card;
    session->units.at(2).detachment = 1;
    REQUIRE(deployArmy(*session, 0));
    const Region & region = session->quickBattleRegion;
    REQUIRE(region.objectiveCount == (morale < 3000 ? 1U : 2U));
    if (morale >= 3000)
    {
        const Position other = session->units.at(2).position;
        CHECK(std::cmp_equal(region.objectives.at(1).front(), other.x));
        CHECK(std::cmp_equal(region.objectives.at(1).back(), other.y));
    }
}

TEST_CASE_METHOD(Deployment, "DeployArmy_Should_KeepExistingObjectives_If_AllSlotsAreFull", "[battle][deployment]")
{
    session->flags = session_flag::quickBattle;
    Region & region = session->quickBattleRegion;
    region.objectiveCount = map_limits::objectiveSlots;
    region.objectives.fill({35, 35});
    const auto before = region.objectives;
    REQUIRE(deployArmy(*session, 0));
    CHECK(region.objectiveCount == map_limits::objectiveSlots);
    CHECK(region.objectives == before);
}

TEST_CASE_METHOD(Muster, "DeployArmy_Should_FindDifferentGroundForEachTypeOnAMixedCard", "[battle][deployment]")
{
    enlist(2, 10);
    heavy.flags = unit_type_flag::vehicle;
    session->units.at(1).unitType = &heavy;
    std::ranges::fill(session->map.tiles.view(), Tile{.sealed = true});
    tile(0, 10) = {.terrain = board::impassableToVehicles};
    tile(0, 20) = {.terrain = board::impassableToFoot};
    REQUIRE(deployArmy(*session, 0));
    CHECK(sameTile(session->units.front().position, Position{0, 10}));
    CHECK(sameTile(session->units.at(1).position, Position{0, 20}));
}
