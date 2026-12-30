#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/deployment_areas.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/deployment.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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

TEST_CASE_METHOD(Muster, "WithinDeploymentAreaLimits_Should_AllowAnArmyWithNoPointCost", "[battle][deployment]")
{
    split(0, 0);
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
    infantry.cost = 10;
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

struct Formation : Muster
{
    Unit * leader = &session->units.front();
    Unit * second = &session->units.at(1);

    Formation()
    {
        session->deploymentAreas = deploymentAreas(0x1200, 0);
        session->moveInFormation = true;
        session->lineFormation = 2;
        enlist(2, 10);
        leader->position = {.x = 5, .y = 8};
        second->position = {.x = 5, .y = 9};
    }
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

TEST_CASE_METHOD(Formation, "CanPlace_Should_AllowOverlapOnlyWithAMovingDetachmentMate", "[battle][deployment]")
{
    const bool together = GENERATE(false, true);
    const int detachment = GENERATE(0, 1);
    CAPTURE(together, detachment);
    session->moveInFormation = together;
    second->detachment = detachment;
    CHECK(canPlace(*session, 5, 9) == (together && (detachment == 0)));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_KeepTheLeaderInPlaceOutsideTheDeploymentArea", "[battle][deployment]")
{
    const bool together = GENERATE(false, true);
    CAPTURE(together);
    session->moveInFormation = together;
    CHECK_FALSE(placeSelected(*session, 15, 8, 2));
    CHECK(sameTile(leader->position, Position{5, 8}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_RejectAnOccupiedTileForASingleUnit", "[battle][deployment]")
{
    session->moveInFormation = false;
    CHECK_FALSE(placeSelected(*session, 5, 9, 2));
    CHECK(sameTile(leader->position, Position{5, 8}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_StopAtTheNextArmyOrDetachment", "[battle][deployment]")
{
    const bool enemy = GENERATE(false, true);
    CAPTURE(enemy);
    second->armyIndex = enemy ? 1 : 0;
    second->detachment = enemy ? 0 : 1;
    REQUIRE(placeSelected(*session, 10, 10, 0));
    CHECK(sameTile(second->position, Position{5, 9}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_SpaceDiagonalRowsAcrossBothColumnParities", "[battle][deployment]")
{
    const int column = GENERATE(8, 9);
    CAPTURE(column);
    enlist(4, 10);
    REQUIRE(placeSelected(*session, column, 10, 1));
    CHECK(sameTile(second->position, Position{column - 2, 11}));
    CHECK(sameTile(session->units.at(2).position, Position{column + 2, 11}));
    CHECK(sameTile(session->units.at(3).position, Position{column, 12}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_UseTheIncomingVehiclesWidthAtARowBreak", "[battle][deployment]")
{
    const auto flags = GENERATE(unit_type_flag::vehicle, unit_type_flag::vehicle | unit_type_flag::wide, unit_type_flag::flyer);
    CAPTURE(flags);
    heavy.flags = flags;
    second->unitType = &heavy;
    session->lineFormation = 1;
    REQUIRE(placeSelected(*session, 8, 10, 0));
    CHECK(second->position.x == ((flags & unit_type_flag::wide) != 0U ? 12 : 10));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_PlaceTheLastUnitOfAFullCard", "[battle][deployment]")
{
    enlist(board::unitsPerCard, 10);
    REQUIRE(placeSelected(*session, 10, 30, 2));
    CHECK(sameTile(session->units.at(15).position, Position{8, 23}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_PreferTheBlockedMembersOwnTileToAnEarlierVacancy", "[battle][deployment]")
{
    tile(10, 11).sealed = true;
    REQUIRE(placeSelected(*session, 10, 10, 0));
    CHECK(sameTile(leader->position, Position{10, 10}));
    CHECK(sameTile(second->position, Position{5, 9}));
}

TEST_CASE_METHOD(Formation,
                 "PlaceSelected_Should_UseTheLeadersVacatedTileWhenTheLeaderTakesTheOnlyOtherOne",
                 "[battle][deployment]")
{
    tile(5, 10).sealed = true;
    REQUIRE(placeSelected(*session, 5, 9, 0));
    CHECK(sameTile(leader->position, Position{5, 9}));
    CHECK(sameTile(second->position, Position{5, 8}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_FindTheFirstOpenTileWhenNoSavedTileFitsTheVehicle", "[battle][deployment]")
{
    heavy.flags = unit_type_flag::vehicle;
    second->unitType = &heavy;
    tile(5, 8).terrain = board::impassableToVehicles;
    tile(5, 10).sealed = true;
    tile(0, 0).sealed = true;
    REQUIRE(canPlace(*session, 5, 9));
    REQUIRE(placeSelected(*session, 5, 9, 0));
    CHECK(sameTile(leader->position, Position{5, 9}));
    CHECK(sameTile(second->position, Position{0, 1}));
}

TEST_CASE_METHOD(Formation, "PlaceSelected_Should_KeepTheDetachmentInItsAreaWhenThereIsNoRoomToReform", "[battle][deployment]")
{
    heavy.flags = unit_type_flag::vehicle;
    second->unitType = &heavy;
    for (Tile & ground : session->map.tiles.view())
    {
        ground.terrain = board::impassableToVehicles;
    }
    tile(5, 9).terrain = board::openTerrain;
    tile(15, 9).terrain = board::openTerrain;
    REQUIRE(canPlace(*session, 5, 9));
    CHECK_FALSE(placeSelected(*session, 5, 9, 0));
    CHECK(sameTile(leader->position, Position{5, 8}));
    CHECK(sameTile(second->position, Position{5, 9}));
}
