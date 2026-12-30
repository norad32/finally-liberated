#include "fl/battle/geometry.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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

TEST_CASE_METHOD(Hillside, "ClampToMap_Should_IncludeTheHiddenRowsAtBothEnds", "[battle][geometry]")
{
    struct Example
    {
        int row;
        int expected;
    };
    const auto example =
        GENERATE(Example{-5, -4}, Example{-4, -4}, Example{-3, -3}, Example{6, 6}, Example{7, 7}, Example{8, 7});
    CAPTURE(example.row);
    CHECK(combat::clampToMap(map, {.x = 1, .y = example.row}).y == example.expected);
}

TEST_CASE_METHOD(Hillside, "ClampToMap_Should_StopAtTheOuterColumns", "[battle][geometry]")
{
    struct Example
    {
        int column;
        int expected;
    };
    const auto example = GENERATE(Example{-1, 0}, Example{0, 0}, Example{1, 1}, Example{2, 2}, Example{3, 2});
    CAPTURE(example.column);
    CHECK(combat::clampToMap(map, {.x = example.column, .y = 2}).x == example.expected);
}

namespace
{

struct RayMap
{
    Map map{};

    RayMap()
    {
        map.width = 4;
        map.height = 12;
    }
};

} // namespace

TEST_CASE_METHOD(RayMap, "ExtendRay_Should_ReachTheVisibleMapEdge", "[battle][geometry]")
{
    struct Ray
    {
        Pixel through;
        Pixel edge;
    };
    const auto ray = GENERATE(Ray{{48, 63}, {48, 0}},
                              Ray{{48, 65}, {48, 127}},
                              Ray{{47, 64}, {0, 64}},
                              Ray{{49, 64}, {95, 64}},
                              Ray{{47, 63}, {0, 16}},
                              Ray{{47, 65}, {0, 112}},
                              Ray{{47, 62}, {16, 0}},
                              Ray{{49, 62}, {80, 0}},
                              Ray{{49, 63}, {95, 17}},
                              Ray{{49, 65}, {95, 111}},
                              Ray{{47, 66}, {16, 127}},
                              Ray{{49, 66}, {79, 127}});
    CAPTURE(ray.through.x, ray.through.y);
    const Pixel edge = combat::extendRay(map, {.x = 48, .y = 64}, ray.through);
    CHECK(edge.x == ray.edge.x);
    CHECK(edge.y == ray.edge.y);
}

TEST_CASE_METHOD(RayMap, "ExtendRay_Should_ReachTheTopEdge_If_TheEndpointsCoincide", "[battle][geometry]")
{
    const Pixel point{.x = 48, .y = 64};
    const Pixel edge = combat::extendRay(map, point, point);
    CHECK(edge.x == 48);
    CHECK(edge.y == 0);
}

TEST_CASE("ExtendRay_Should_EndAtTheLastVisiblePixel_If_AProjectileMissesToTheEast", "[battle][geometry]")
{
    Map map{};
    map.width = 71;
    map.height = 78;
    const Pixel end = combat::extendRay(map, {.x = 558, .y = 872}, {.x = 1920, .y = 632});
    CHECK(end.x == 2239);
    CHECK(end.y == 576);
}

TEST_CASE_METHOD(RayMap, "ExtendRay_Should_KeepTheDestination_If_TheShotMissesTheMap", "[battle][geometry]")
{
    struct Ray
    {
        Pixel from;
        Pixel to;
    };
    const auto ray =
        GENERATE(Ray{{90, -16}, {89, -17}}, Ray{{8, -16}, {9, -17}}, Ray{{90, 144}, {89, 145}}, Ray{{8, 144}, {9, 145}});
    CAPTURE(ray.from.y, ray.to.x);
    const Pixel end = combat::extendRay(map, ray.from, ray.to);
    CHECK(end.x == ray.to.x);
    CHECK(end.y == ray.to.y);
}

TEST_CASE_METHOD(RayMap, "ExtendRay_Should_UseTheTopInterceptEvenBehindTheShooter", "[battle][geometry]")
{
    const Pixel edge = combat::extendRay(map, {.x = 48, .y = -16}, {.x = 47, .y = -17});
    CHECK(edge.x == 64);
    CHECK(edge.y == 0);
}

TEST_CASE("Project_Should_RotateTheOffsetInAllEightDirections", "[battle][geometry]")
{
    struct Bearing
    {
        int direction;
        Pixel offset;
    };
    const auto bearing = GENERATE(Bearing{0, {11, -5}},
                                  Bearing{1, {10, -1}},
                                  Bearing{2, {10, 5}},
                                  Bearing{3, {0, 5}},
                                  Bearing{4, {-11, 5}},
                                  Bearing{5, {-10, 1}},
                                  Bearing{6, {-10, -5}},
                                  Bearing{7, {0, -5}});
    CAPTURE(bearing.direction);
    const Pixel projected = combat::project(bearing.direction, {.x = 11, .y = -5});
    CHECK(projected.x == bearing.offset.x);
    CHECK(projected.y == bearing.offset.y);
}
