#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/deployment.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <span>

using test_support::Deployment;
using test_support::Muster;

TEST_CASE_METHOD(Deployment, "CanPlace_Should_AllowReliefCentre_If_ArmyDefends", "[battle][deployment]")
{
    session->deploymentAreas = deploymentAreas(relief, 1);
    CHECK(canPlace(*session, 35, 35));
}

TEST_CASE_METHOD(Deployment, "CanPlace_Should_RejectGapBetweenDeploymentAreas", "[battle][deployment]")
{
    session->deploymentAreas = deploymentAreas(relief, 1);
    CHECK_FALSE(canPlace(*session, 50, 35));
}

TEST_CASE_METHOD(Deployment, "PlaceSelected_Should_MoveUnitBetweenDeploymentAreas", "[battle][deployment]")
{
    session->deploymentAreas = deploymentAreas(relief, 1);
    session->units.front().position = {.x = 60, .y = 35};
    REQUIRE(placeSelected(*session, 35, 35, 0));
    CHECK(session->units.front().position.x == 35);
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_AcceptFlank_If_ShareEqualsLimit", "[battle][deployment]")
{
    split(25, 75);
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_RejectFlank_If_ShareExceedsLimit", "[battle][deployment]")
{
    split(26, 74);
    CHECK_FALSE(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_RoundShareDown", "[battle][deployment]")
{
    split(259, 741);
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_IgnoreOpponent", "[battle][deployment]")
{
    split(26, 74);
    session->units.front().armyIndex = 1;
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_IgnoreStrikeCraftPosition", "[battle][deployment]")
{
    split(26, 74);
    infantry.flags = unit_type_flag::strikeCraft;
    CHECK(withinDeploymentAreaLimits(*session, 0));
}

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_RejectRelief_If_CentreIsEmpty", "[battle][deployment]")
{
    session->deploymentAreas = deploymentAreas(relief, 1);
    infantry.price = 10;
    session->units.front().armyIndex = 1;
    session->units.front().position = {.x = 60, .y = 35};
    CHECK_FALSE(withinDeploymentAreaLimits(*session, 1));
}

namespace
{

struct Column : Deployment
{
    UnitType tank{.flags = 0x50U | unit_type_flag::wide};

    void advance(UnitType & type)
    {
        session->deploymentAreas = deploymentAreas(relief, 1);
        session->count = 2;
        session->moveInFormation = true;
        session->lineFormation = 2;

        for (Unit & unit : std::span{session->units}.first(2))
        {
            unit = session->units.front();
            unit.unitType = &type;
            unit.position = {.x = 60, .y = 35};
        }

        REQUIRE(placeSelected(*session, 35, 35, 0));
    }

    [[nodiscard]] int spacing() const { return session->units.at(1).position.y - session->units.front().position.y; }
};

} // namespace

TEST_CASE_METHOD(Column, "PlaceSelected_Should_KeepInfantryTogether_If_DetachmentMoves", "[battle][deployment]")
{
    advance(infantry);
    CHECK(spacing() == 1);
}

TEST_CASE_METHOD(Column, "PlaceSelected_Should_LeaveGapBetweenLargeVehicles_If_DetachmentMoves", "[battle][deployment]")
{
    advance(tank);
    CHECK(spacing() == 2);
}
