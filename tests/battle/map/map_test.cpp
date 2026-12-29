#include "fl/battle/grid.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/catalogue.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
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
