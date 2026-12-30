#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "support/deployment.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>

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
