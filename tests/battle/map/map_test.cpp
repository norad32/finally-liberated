#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <utility>
#include <vector>

namespace
{

using Tiles = std::vector<std::pair<int, int>>;

struct Field
{
    static constexpr int rows = 6;
    Map map{};

    Field()
    {
        map.width = 5;
        map.height = rows + (2 * map_limits::rowBias);
        map.tiles.allocate(70);
        REQUIRE(map.tiles);
    }
};

} // namespace

TEST_CASE_METHOD(Field, "MapTile_Should_IncludeHiddenRowsAroundMap", "[battle][map]")
{
    CHECK(mapTile(map, 0, -map_limits::rowBias) == &map.tiles.at(0));
    CHECK(mapTile(map, 4, rows + map_limits::rowBias - 1) == &map.tiles.at(69));
}

TEST_CASE_METHOD(Field, "MapTile_Should_BeNull_If_TileLiesOutsideMap", "[battle][map]")
{
    CHECK(mapTile(map, -1, 0) == nullptr);
    CHECK(mapTile(map, 5, 0) == nullptr);
    CHECK(mapTile(map, 0, -map_limits::rowBias - 1) == nullptr);
    CHECK(mapTile(map, 0, rows + map_limits::rowBias) == nullptr);
}

TEST_CASE_METHOD(Field, "FreeMap_Should_ReleasePreviouslyAvailableTiles", "[battle][map]")
{
    REQUIRE(mapTile(map, 2, 1));
    freeMap(map);
    CHECK(mapTile(map, 2, 1) == nullptr);
}

TEST_CASE_METHOD(Field, "CanEntrench_Should_RejectLocationsOutsideTheMap", "[battle][map]")
{
    CHECK_FALSE(canEntrench(map, 5, 0));
}

TEST_CASE_METHOD(Field, "CanEntrench_Should_RejectRoadsAndBuildings", "[battle][map]")
{
    const int terrain = GENERATE(board::roadTerrain, board::buildingTerrain);
    CAPTURE(terrain);
    Tile * tile = mapTile(map, 2, 1);
    REQUIRE(tile);
    tile->terrain = terrain;
    CHECK_FALSE(canEntrench(map, 2, 1));
}

TEST_CASE_METHOD(Field, "CanEntrench_Should_AllowOpenGroundOutsideACity", "[battle][map]")
{
    CHECK(canEntrench(map, 2, 1));
}

TEST_CASE("ViewWidth_Should_AllowForTheInterfacePanel", "[battle][map]")
{
    Map map{};
    CHECK(map.viewWidth() == 480);
    map.fullWidth = true;
    CHECK(map.viewWidth() == 640);
}

TEST_CASE_METHOD(Field, "MarkWreck_Should_LeaveTheTileOpen_If_TheUnitIsInfantryOrABike", "[battle][map]")
{
    const auto flags = GENERATE(unit_type_flag::infantry, 0x80U);
    CAPTURE(flags);
    const UnitType type{.flags = flags};
    markWreck(map, type, {.x = 2, .y = 1}, 0);
    const Tile * tile = mapTile(map, 2, 1);
    REQUIRE(tile);
    CHECK_FALSE(tile->sealed);
}

TEST_CASE_METHOD(Field, "MarkWreck_Should_SealTheAnchorEvenInColumnZero", "[battle][map]")
{
    const UnitType tank{.flags = unit_type_flag::vehicle};
    markWreck(map, tank, {.x = 0, .y = 2}, 0);
    const Tile * tile = mapTile(map, 0, 2);
    REQUIRE(tile);
    CHECK(tile->sealed);
}

TEST_CASE_METHOD(Field, "MarkWreck_Should_SealOnlyExtraTilesBeyondColumnZero", "[battle][map]")
{
    UnitType tank{.flags = unit_type_flag::vehicle | unit_type_flag::wide};
    tank.footprintByFacing.front() = 0x44U;
    markWreck(map, tank, {.x = 2, .y = 2}, 0);
    const Tile * west = mapTile(map, 0, 2);
    const Tile * east = mapTile(map, 4, 2);
    REQUIRE(west);
    REQUIRE(east);
    CHECK_FALSE(west->sealed);
    CHECK(east->sealed);
}

TEST_CASE_METHOD(Field, "MarkWreck_Should_IgnoreAWreckAnchoredOutsideTheMap", "[battle][map]")
{
    UnitType tank{.flags = unit_type_flag::vehicle | unit_type_flag::wide};
    tank.footprintByFacing.front() = 0x40U;
    markWreck(map, tank, {.x = 5, .y = 2}, 0);
    const Tile * tile = mapTile(map, 3, 2);
    REQUIRE(tile);
    CHECK_FALSE(tile->sealed);
}

TEST_CASE_METHOD(Field, "MarkWreck_Should_KeepTheOnMapPartOfAnOverhangingWreck", "[battle][map]")
{
    UnitType tank{.flags = unit_type_flag::vehicle | unit_type_flag::wide};
    tank.footprintByFacing.front() = 0x44U;
    markWreck(map, tank, {.x = 4, .y = 2}, 0);
    const Tile * tile = mapTile(map, 2, 2);
    REQUIRE(tile);
    CHECK(tile->sealed);
}

namespace
{

// The tiles one unit covers besides its own at column four or five.
Tiles extraTiles(const UnitType & type, int column)
{
    Tiles tiles;
    forEachExtraTile(type, {.x = column, .y = 5, .facing = 2}, [&tiles](Position tile) { tiles.emplace_back(tile.x, tile.y); });
    return tiles;
}

} // namespace

TEST_CASE("ForEachExtraTile_Should_VisitTilesOfCurrentFacing_If_VehicleIsLarge", "[battle][map]")
{
    UnitType type{.flags = unit_type_flag::wide};
    type.footprintByFacing.at(2) = 0b00001010U; // North-east and south-east.
    CHECK(extraTiles(type, 4) == Tiles{{5, 5}, {5, 6}});
    CHECK(extraTiles(type, 5) == Tiles{{6, 4}, {6, 5}});
}

TEST_CASE("ForEachExtraTile_Should_VisitNothing_If_VehicleIsSmall", "[battle][map]")
{
    UnitType type{};
    type.footprintByFacing.fill(0xffU);
    CHECK(extraTiles(type, 4).empty());
}
