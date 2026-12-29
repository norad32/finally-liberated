#include "fl/battle/buildings.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include "support/two_units.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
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
