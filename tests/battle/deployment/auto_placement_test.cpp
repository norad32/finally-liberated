#include "fl/battle/army.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "support/deployment.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

using test_support::Deployment;
using test_support::Muster;

TEST_CASE_METHOD(Deployment, "DeployForce_Should_FaceUnitAlongItsDeploymentArea_If_HomeEdgeIsBlocked", "[battle][deployment]")
{
    session->scenario = flankAttack;
    blockHomeEdge();
    REQUIRE(deployForce(*session, 0));
    const auto & position = session->units.front().position;
    REQUIRE(position.x >= 50);
    CHECK(board::heading(position.facing) == (position.y < 10 ? 4 : 0));
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_LeaveFlankUnshaded_If_PlayerLeadsFlankAttack", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployForce(*session, 0));
    CHECK_FALSE(cell(60, 5).outside);
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_ShadeGapBetweenDeploymentAreas", "[battle][deployment]")
{
    session->scenario = flankAttack;
    REQUIRE(deployForce(*session, 0));
    CHECK(cell(60, 35).outside);
}

TEST_CASE_METHOD(Deployment, "DeployForce_Should_KeepSecondAllyInItsStrip", "[battle][deployment]")
{
    session->scenario = 0x1200;
    session->armyCount = 3;
    session->armies.front().armyType = session->armies.at(2).armyType = army_type::imperial;
    session->armies.at(1).armyType = army_type::ork;
    session->armies.at(2).cards.front() = &card;
    session->units.front().armyIndex = 2;

    // Cover makes every tile worth defending.
    for (Cell & tile : session->map.cells.view())
    {
        tile.terrain = 1;
    }

    REQUIRE(deployForce(*session, 2));
    CHECK(session->units.front().position.y >= 35);
}

TEST_CASE_METHOD(Muster, "DeployForce_Should_RespectFlankLimits", "[battle][deployment]")
{
    session->scenario = flankAttack;
    enlist(8, 10);
    REQUIRE(deployForce(*session, 0));
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "DeployForce_Should_UseHomeEdge_If_UnitExceedsEveryLimit", "[battle][deployment]")
{
    session->scenario = relief;
    enlist(1, 100);
    session->units.front().armyIndex = 1;
    session->armies.at(1).cards.front() = &card;
    REQUIRE(deployForce(*session, 1));
    CHECK(session->units.front().position.x >= 55);
}
