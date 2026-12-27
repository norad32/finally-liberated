#include "battle/map/map.hpp"
#include "fl/battle.hpp"
#include "fl/battle/grid.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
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
        map.cells.allocate(70);
        REQUIRE(map.cells);
    }
};

} // namespace

TEST_CASE_METHOD(Field, "MapCell_Should_IncludeHiddenRowsAroundMap", "[battle][map]")
{
    CHECK(mapCell(&map, 0, -map_limits::rowBias) == &map.cells.at(0));
    CHECK(mapCell(&map, 4, rows + map_limits::rowBias - 1) == &map.cells.at(69));
}

TEST_CASE_METHOD(Field, "MapCell_Should_BeNull_If_TileLiesOutsideMap", "[battle][map]")
{
    CHECK(mapCell(&map, -1, 0) == nullptr);
    CHECK(mapCell(&map, 5, 0) == nullptr);
    CHECK(mapCell(&map, 0, -map_limits::rowBias - 1) == nullptr);
    CHECK(mapCell(&map, 0, rows + map_limits::rowBias) == nullptr);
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

TEST_CASE("ForEachExtraTile_Should_VisitTilesOfCurrentHeading_If_VehicleIsLarge", "[battle][map]")
{
    UnitType type{.flags = unit_type_flag::wide};
    type.facing.at(2) = 0b00001010U; // North-east and south-east.
    CHECK(extraTiles(type, 4) == Tiles{{5, 5}, {5, 6}});
    CHECK(extraTiles(type, 5) == Tiles{{6, 4}, {6, 5}});
}

TEST_CASE("ForEachExtraTile_Should_VisitNothing_If_VehicleIsSmall", "[battle][map]")
{
    UnitType type{};
    type.facing.fill(0xffU);
    CHECK(extraTiles(type, 4).empty());
}

namespace
{

// A building whose only footprint tile lies one column to its right.
struct Building : Field
{
    static constexpr std::array<uint8_t, 8> footprint{1, 0, 0, 0, 2, 0, 0, 0};

    Building()
    {
        map.objects.allocate(1);
        REQUIRE(map.objects);
        map.structures = 1;
        map.objects.at(0).footprint = {.p = footprint.data(), .left = footprint.size()};
        map.objects.at(0).y = 2;
    }

    void placeAt(int column) { map.objects.at(0).x = static_cast<int16_t>(column); }
};

} // namespace

TEST_CASE_METHOD(Building, "FindStructure_Should_LowerOddColumns_If_BuildingStandsInEvenColumn", "[battle][map]")
{
    placeAt(2);
    CHECK(findStructure(&map, 3, 3) != nullptr);
    CHECK(findStructure(&map, 3, 2) == nullptr);
}

TEST_CASE_METHOD(Building, "FindStructure_Should_KeepRow_If_BuildingStandsInOddColumn", "[battle][map]")
{
    placeAt(1);
    CHECK(findStructure(&map, 2, 2) != nullptr);
}

TEST_CASE("IsCrater_Should_RecogniseBothThemes", "[battle][map]")
{
    CHECK(isCrater(Structure{.name = {"A_HOLE1"}}));
    CHECK(isCrater(Structure{.name = {"B_HOLE3"}}));
    CHECK_FALSE(isCrater(Structure{.name = {"HOUSE1"}}));
    CHECK_FALSE(isCrater(Structure{}));
}
