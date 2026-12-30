#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment_edge.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <memory>

namespace
{

constexpr Tile exitTile{.terrain = board::impassableTerrain, .feature = 0xf0};

struct MapEdges
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();

    MapEdges()
    {
        auto & map = battlefield->map;
        map.width = 70;
        map.height = 78;
        map.tiles.allocate(size_t{70} * 78);
        REQUIRE(map.tiles);
    }

    void setTile(int row, Tile tile) const
    {
        Tile * destination = mapTile(battlefield->map, 35, row);
        REQUIRE(destination);
        *destination = tile;
    }
};

} // namespace

TEST_CASE("ArmyEdge_Should_FollowTheDeploymentEdgeOfTheSide", "[battle][deployment]")
{
    struct Example
    {
        int scenario;
        int armyIndex;
        int column;
        int row;
    };

    const auto example = GENERATE(Example{0x1100, 0, 68, 35},
                                  Example{0x1100, 1, 1, 35},
                                  Example{0x1200, 2, 1, 35},
                                  Example{0x1200, 3, 68, 35},
                                  Example{0x1300, 0, 35, 1},
                                  Example{0x1400, 0, 35, 68},
                                  Example{0x329, 0, 68, 35},
                                  Example{0x32a, 1, 35, 68},
                                  Example{0x32b, 1, 35, 1});
    CAPTURE(example.scenario, example.armyIndex);
    const auto battlefield = std::make_unique<Battlefield>();
    battlefield->scenario = example.scenario;
    battlefield->armyCount = 4;
    battlefield->armies.at(0).armyType = army_type::imperial;
    battlefield->armies.at(1).armyType = army_type::ork;
    battlefield->armies.at(2).armyType = army_type::imperial;
    battlefield->armies.at(3).armyType = army_type::ork;

    const Position edge = armyEdge(*battlefield, example.armyIndex);
    CHECK(edge.x == example.column);
    CHECK(edge.y == example.row);
}

TEST_CASE("IsExitTile_Should_RejectMissingTiles", "[battle][deployment]")
{
    CHECK_FALSE(isExitTile(nullptr));
}

TEST_CASE("IsExitTile_Should_RequireAnImpassableTileAtMaximumHeight", "[battle][deployment]")
{
    const auto tile = GENERATE(Tile{.terrain = board::impassableTerrain, .feature = 0xef},
                               Tile{.terrain = board::openTerrain, .feature = 0xf0},
                               Tile{.terrain = board::impassableToVehicles, .feature = 0xff});
    CAPTURE(tile.terrain, tile.feature);
    CHECK_FALSE(isExitTile(&tile));
}

TEST_CASE("IsExitTile_Should_IgnoreExtraTerrainAndFeatureFlags", "[battle][deployment]")
{
    const auto tile = GENERATE(exitTile, Tile{.terrain = 0x85, .feature = 0xff});
    CAPTURE(tile.terrain, tile.feature);
    CHECK(isExitTile(&tile));
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_KeepTheGoalInsideTheSideColumns", "[battle][deployment]")
{
    struct Example
    {
        int goal;
        int column;
    };

    const auto example =
        GENERATE(Example{0, 1}, Example{1, 1}, Example{2, 2}, Example{67, 67}, Example{68, 68}, Example{69, 68});
    CAPTURE(example.goal);
    CHECK(boundaryTile(*battlefield, {.x = example.goal, .y = 35}).x == example.column);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_StopAtTheFirstNonExitFromTheNorth", "[battle][deployment]")
{
    setTile(0, exitTile);
    setTile(1, exitTile);
    setTile(3, exitTile);
    const int row = GENERATE(0, 1);
    CAPTURE(row);
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = row}).y == 2);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_StopAtRowFive_If_TheNorthernExitsContinue", "[battle][deployment]")
{
    for (int row = 1; row <= 5; row++)
    {
        setTile(row, exitTile);
    }
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = 1}).y == 5);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_LeaveInteriorRowsAlone", "[battle][deployment]")
{
    const int row = GENERATE(2, 67);
    CAPTURE(row);
    setTile(row, exitTile);
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = row}).y == row);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_StopBeforeASouthernExit", "[battle][deployment]")
{
    setTile(70, exitTile);
    const int row = GENERATE(68, 69, 70);
    CAPTURE(row);
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = row}).y == 69);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_StopBeforeAnImpassableLastRow", "[battle][deployment]")
{
    setTile(72, {.terrain = board::impassableTerrain});
    setTile(73, {.terrain = board::impassableTerrain});
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = 68}).y == 72);
}

TEST_CASE_METHOD(MapEdges, "BoundaryTile_Should_UseTheLastRow_If_TheSouthIsOpen", "[battle][deployment]")
{
    CHECK(boundaryTile(*battlefield, {.x = 35, .y = 68}).y == 73);
}
