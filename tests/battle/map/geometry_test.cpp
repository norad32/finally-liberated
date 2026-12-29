#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include <catch2/catch_test_macros.hpp>
#include <type_traits>

namespace
{

struct Hillside
{
    Map map{};
    static constexpr Position even{.x = 2, .y = 3};
    static constexpr Position odd{.x = 1, .y = 3};

    Hillside()
    {
        map.width = 3;
        map.height = 12;
        map.tiles.allocate(36);
        REQUIRE(map.tiles);
        // Both columns use set 3, elevation 2 and the first slope tile.
        map.tiles.at(31).flags = 0x00a3;
        map.tiles.at(19).flags = 0x00a3;
    }
};

} // namespace

TEST_CASE_METHOD(Hillside, "ScreenY_Should_LiftSlope_If_TerrainKindIsZero", "[battle][geometry]")
{
    CHECK(screenY(map, even) == 72);
}

TEST_CASE_METHOD(Hillside, "GroundY_Should_IgnoreSlope_If_TerrainKindIsZero", "[battle][geometry]")
{
    CHECK(groundY(map, even) == 80);
}

TEST_CASE_METHOD(Hillside, "GroundY_Should_LiftSlope_If_SelectedTerrainKindIsNonzero", "[battle][geometry]")
{
    map.sets.at(3).kind = 1;
    CHECK(groundY(map, even) == 72);
}

TEST_CASE_METHOD(Hillside, "ScreenY_Should_OmitHalfTileOffset_If_ColumnIsOdd", "[battle][geometry]")
{
    CHECK(screenY(map, odd) == 56);
}

TEST_CASE_METHOD(Hillside, "GroundY_Should_KeepElevationWithoutLift_If_TileIsZero", "[battle][geometry]")
{
    map.sets.at(3).kind = 1;
    map.tiles.at(19).flags = 0x0023;
    CHECK(groundY(map, odd) == 64);
}

TEST_CASE_METHOD(Hillside, "ScreenY_Should_LiftLastSlopeTile", "[battle][geometry]")
{
    map.tiles.at(31).flags = 0x0723;
    CHECK(screenY(map, even) == 72);
}

TEST_CASE_METHOD(Hillside, "GroundY_Should_IgnoreSlopeCorrection_If_TileIsFirstFlatTile", "[battle][geometry]")
{
    map.sets.at(3).kind = 1;
    map.tiles.at(31).flags = 0x07a3;
    CHECK(groundY(map, even) == 80);
}

TEST_CASE("Tile_Should_NotPassForPixel", "[battle][geometry]")
{
    STATIC_CHECK_FALSE(std::is_convertible_v<TilePosition, Pixel>);
    STATIC_CHECK_FALSE(std::is_convertible_v<Position, Pixel>);
    STATIC_CHECK_FALSE(std::is_convertible_v<Pixel, TilePosition>);
}
