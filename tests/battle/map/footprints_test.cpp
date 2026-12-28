#include "battle/map/footprints.hpp"
#include "fl/battle/map.hpp"
#include "fl/io/reader.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

// A building whose only footprint tile lies one column to its right.
struct BuildingFixture
{
    static constexpr std::array<uint8_t, 8> footprint{1, 0, 0, 0, 2, 0, 0, 0};
    Map map{};

    BuildingFixture()
    {
        map.objects.allocate(1);
        REQUIRE(map.objects);
        map.buildings = 1;
        map.objects.at(0).footprint = {.p = footprint.data(), .left = footprint.size()};
        map.objects.at(0).y = 2;
    }

    void placeAt(int column) { map.objects.at(0).x = static_cast<int16_t>(column); }
};

} // namespace

TEST_CASE_METHOD(BuildingFixture, "FindBuilding_Should_LowerOddColumns_If_BuildingStandsInEvenColumn", "[battle][map]")
{
    placeAt(2);
    CHECK(findBuilding(map, 3, 3) != nullptr);
    CHECK(findBuilding(map, 3, 2) == nullptr);
}

TEST_CASE_METHOD(BuildingFixture, "FindBuilding_Should_KeepRow_If_BuildingStandsInOddColumn", "[battle][map]")
{
    placeAt(1);
    CHECK(findBuilding(map, 2, 2) != nullptr);
}

TEST_CASE("IsCrater_Should_RecogniseBothThemes", "[battle][map]")
{
    CHECK(isCrater(Building{.name = {"A_HOLE1"}}));
    CHECK(isCrater(Building{.name = {"B_HOLE3"}}));
    CHECK_FALSE(isCrater(Building{.name = {"HOUSE1"}}));
    CHECK_FALSE(isCrater(Building{}));
}
