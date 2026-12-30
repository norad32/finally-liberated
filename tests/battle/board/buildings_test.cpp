#include "fl/battle/buildings.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "support/two_units.hpp"
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

// A one-storey building covers the tile of the human's unit.
struct BuildingFixture : test_support::TwoUnits
{
    static constexpr std::array<uint8_t, 8> footprint{0, 0, 0, 0, 2, 0, 0, 0};

    BuildingFixture()
    {
        Map & map = session->map;
        map.objects.allocate(1);
        REQUIRE(map.objects);
        map.buildings = 1;
        map.objects.at(0).footprint = {.p = footprint.data(), .left = footprint.size()};
        map.objects.at(0).x = static_cast<int16_t>(shooter->position.x);
        map.objects.at(0).y = static_cast<int16_t>(shooter->position.y);
        shooter->flags |= binary::bit(session->viewer);
    }

    // The game draws an occupied building see-through.
    bool occupied()
    {
        checkBuildings(*session);
        return session->map.objects.at(0).flags != 0;
    }

    Tile & tile(int x, int y)
    {
        Tile * ground = mapTile(session->map, x, y);
        REQUIRE(ground);
        return *ground;
    }
};

} // namespace

TEST_CASE_METHOD(BuildingFixture, "CheckBuildings_Should_MarkOccupiedBuilding", "[battle][buildings]")
{
    CHECK(occupied());
}

TEST_CASE_METHOD(BuildingFixture, "CheckBuildings_Should_ClearMark_If_UnitLeaves", "[battle][buildings]")
{
    REQUIRE(occupied());
    shooter->position = {.x = 2, .y = 2};
    CHECK_FALSE(occupied());
}

TEST_CASE_METHOD(BuildingFixture, "CheckBuildings_Should_NotRevealHiddenEnemy", "[battle][buildings]")
{
    shooter->position = {.x = 2, .y = 2};
    target->position = {.x = 10, .y = 10};
    CHECK_FALSE(occupied());
}

TEST_CASE_METHOD(BuildingFixture, "CheckBuildings_Should_IgnoreFootprintTilesBeyondTheMap", "[battle][buildings]")
{
    const int column = GENERATE(-1, 10, 24);
    CAPTURE(column);
    session->map.objects.at(0).x = static_cast<int16_t>(column);
    CHECK(occupied() == (column == 10));
}

TEST_CASE_METHOD(BuildingFixture, "CheckBuildings_Should_StopAtTheTopOfTheMap", "[battle][buildings]")
{
    constexpr std::array<uint8_t, 8> twoStoreys{0, 0, 0, 0, 4, 0, 0, 0};
    auto & building = session->map.objects.at(0);
    building.footprint = {.p = twoStoreys.data(), .left = twoStoreys.size()};
    building.y = 0;
    shooter->position.y = -1;
    CHECK_FALSE(occupied());
}

TEST_CASE_METHOD(BuildingFixture, "RefreshBuildings_Should_RedrawOnlyWhenTheBuildingObscuresTheUnit", "[battle][buildings]")
{
    const auto height = GENERATE(2U, 3U, 4U);
    CAPTURE(height);
    tile(10, 11).feature = static_cast<uint8_t>(height << 4U);
    refreshBuildings(*session, {.x = 8, .y = 10}, shooter->position);
    CHECK(session->map.stale == (height >= 3));
}

TEST_CASE_METHOD(BuildingFixture, "RefreshBuildings_Should_IgnoreARaisedRoad", "[battle][buildings]")
{
    Tile & road = tile(10, 10);
    road.road = true;
    road.feature = 0xf0;
    refreshBuildings(*session, {.x = 8, .y = 10}, shooter->position);
    CHECK_FALSE(session->map.stale);
}

TEST_CASE_METHOD(BuildingFixture, "RefreshBuildings_Should_RestoreAnOpaqueBuildingWhenTheUnitLeaves", "[battle][buildings]")
{
    REQUIRE(occupied());
    const Position from = shooter->position;
    tile(10, 10).feature = 0x20;
    shooter->position = {.x = 8, .y = 10};
    refreshBuildings(*session, from, shooter->position);
    CHECK(session->map.objects.at(0).flags == 0);
    CHECK(session->map.stale);
}

TEST_CASE_METHOD(BuildingFixture, "RefreshBuildings_Should_LeaveOtherColumnsAlone", "[battle][buildings]")
{
    tile(6, 10).feature = 0x20;
    refreshBuildings(*session, {.x = 6, .y = 10}, {.x = 8, .y = 10});
    CHECK(session->map.objects.at(0).flags == 0);
    CHECK_FALSE(session->map.stale);
}
