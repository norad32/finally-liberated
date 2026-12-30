#include "fl/battle/battle_game.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/asset.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "fl/io/save/battle_file.hpp"
#include "support/allocation_failure.hpp"
#include "support/building_archive.hpp"
#include "support/sprite_files.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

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
        map.objects.at(0).damage = 1;
        map.objects.at(0).footprint = {.p = footprint.data(), .left = footprint.size()};
        map.objects.at(0).y = 2;
    }

    void placeAt(int column) { map.objects.at(0).x = static_cast<int16_t>(column); }
};

using save_io::battle_file::BuildingRecord;

struct Bombardment
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    Weapon shell{.flags = weapon_flag::indirectClass, .penetration = 50};
    BuildingRecord tower{.name = {"TOWER0"}, .x = 4, .y = 2, .cost = board::buildingTerrain, .ruinCost = 1, .damage = 9};

    Bombardment()
    {
        field->battle = std::make_unique<Battle>();
        auto & map = field->map;
        map.width = 10;
        map.height = 14;
        map.tiles.allocate(140);
        REQUIRE(map.tiles);
        const std::string footprint{test_support::buildingArchive.substr(77)};
        std::string block = footprint;
        block.at(46) = 3;
        block.append("\x06\0\0\0\x02\0\x01\0", 8);
        block.append("\0\0\x08\0\x02\0\x01\0", 8);
        const auto archive = test_support::archive({
            {"A_HOLE1.bdg", footprint},
            {"A_HOLE2.bdg", footprint},
            {"A_HOLE3.bdg", footprint},
            {"B_HOLE1.bdg", footprint},
            {"B_HOLE2.bdg", footprint},
            {"B_HOLE3.bdg", footprint},
            {"C_HOLE0.bdg", footprint},
            {"C_HOLE1.bdg", footprint},
            {"TOWER0.bdg", footprint},
            {"TOWER1.bdg", footprint},
            {"BLOCK0.bdg", block},
            {"BLOCK1.bdg", footprint},
            {"HOUSE1.bdg", footprint},
            {"SHED0.bdg", footprint},
        });
        map.buildingArchive = Asset{archive.size()};
        REQUIRE(map.buildingArchive.bytes != nullptr);
        std::ranges::copy(archive, map.buildingArchive.bytes);
    }

    void blast()
    {
        auto & battle = *field->battle;
        battle.shots.front() = Projectile{
            .weapon = &shell,
            .target = -1,
            .area = 1,
            .tile = {.x = 4, .y = 2},
            .flight = {.remaining = 1, .sheet = -1},
        };
        battle.shotCount = 1;
        advanceProjectiles(game, 1);
        REQUIRE(battle.shotCount == 0);
    }

    [[nodiscard]] const Building & object() const
    {
        REQUIRE(field->map.buildings == 1);
        return field->map.objects.at(0);
    }
};

} // namespace

TEST_CASE_METHOD(BuildingFixture, "FindDamageable_Should_LowerOddColumns_If_BuildingStandsInEvenColumn", "[battle][map]")
{
    placeAt(2);
    CHECK(findDamageable(map, 3, 3) != nullptr);
    CHECK(findDamageable(map, 3, 2) == nullptr);
}

TEST_CASE_METHOD(BuildingFixture, "FindDamageable_Should_KeepRow_If_BuildingStandsInOddColumn", "[battle][map]")
{
    placeAt(1);
    CHECK(findDamageable(map, 2, 2) != nullptr);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_UseTheMapThemeForANewCrater", "[battle][map]")
{
    const bool city = GENERATE(false, true);
    CAPTURE(city);
    field->map.city = city;
    blast();
    CHECK(std::string_view{object().name.data()} == (city ? "B_HOLE1" : "A_HOLE1"));
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_DeepenCratersOfEitherThemeAfterTwoMoreHits", "[battle][map]")
{
    const bool city = GENERATE(false, true);
    CAPTURE(city);
    field->map.city = city;
    blast();
    blast();
    REQUIRE(object().name.at(6) == '1');
    blast();
    CHECK(std::string_view{object().name.data()} == (city ? "B_HOLE2" : "A_HOLE2"));
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_NeverDeepenACraterPastTheThirdStage", "[battle][map]")
{
    field->map.city = true;
    for (int i = 0; i < 11; i++)
    {
        blast();
    }
    CHECK(std::string_view{object().name.data()} == "B_HOLE3");
    CHECK(object().resistance == 4);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_ChangeTravelCostOnlyAfterACraterDeepens", "[battle][map]")
{
    const Tile * tile = mapTile(field->map, 4, 2);
    REQUIRE(tile);
    blast();
    REQUIRE(board::terrainKind(tile->terrain) == board::openTerrain);
    blast();
    blast();
    CHECK(board::terrainKind(tile->terrain) == 1);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_LeaveTheGroundIntactWithoutTheCraterArtwork", "[battle][map]")
{
    field->map.buildingArchive = {};
    blast();
    CHECK(field->map.buildings == 0);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_StopAddingCratersAtTheSavedBuildingLimit", "[battle][map]")
{
    const int count = GENERATE(65534, 65535);
    CAPTURE(count);
    Map & map = field->map;
    map.objects.allocate(count);
    REQUIRE(map.objects);
    map.buildings = count;
    blast();
    REQUIRE(map.buildings == 65535);
    CHECK(std::string_view{map.objects.at(65534).name.data()} == (count == 65534 ? "A_HOLE1" : ""));
}

TEST_CASE_METHOD(Bombardment,
                 "AdvanceProjectiles_Should_LeaveExistingBuildingsIntact_If_ACraterCannotBeAllocated",
                 "[battle][map]")
{
    tower.x = 8;
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    const test_support::AllocationFailure failure{2 * sizeof(Building)};
    blast();
    REQUIRE(failure.triggered());
    CHECK(findDamageable(field->map, 8, 2) == &object());
    CHECK(field->map.buildings == 1);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_KeepTheCrater_If_ItsNextStageIsMissing", "[battle][map]")
{
    tower.name = {"C_HOLE1"};
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "C_HOLE1");
    CHECK(object().resistance == 4);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_NotDeepenAStageZeroCrater", "[battle][map]")
{
    tower.name = {"C_HOLE0"};
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "C_HOLE0");
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_CrushOccupantsOnlyOnBuildingOrImpassableTerrain", "[battle][map]")
{
    const auto cost = GENERATE(board::buildingTerrain, board::impassableTerrain, board::roadTerrain);
    CAPTURE(cost);
    tower.cost = static_cast<uint32_t>(cost);
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    const UnitType tank{.flags = unit_type_flag::vehicle};
    const UnitTiming timing{};
    field->count = 2;
    Unit & bystander = field->units.front();
    bystander.unitType = &tank;
    bystander.timing = &timing;
    bystander.position = {.x = 8, .y = 5};
    Unit & occupant = field->units.at(1);
    occupant.unitType = &tank;
    occupant.timing = &timing;
    occupant.position = {.x = 4, .y = 2};
    game.random.counter = 8;
    blast();
    REQUIRE(std::string_view{object().name.data()} == "TOWER1");
    CHECK(occupant.isDestroyed() == (cost != board::roadTerrain));
    CHECK_FALSE(bystander.isDestroyed());
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_NotWrapZeroBuildingResistance", "[battle][map]")
{
    shell.penetration = 0;
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(object().resistance == 0);
    CHECK(std::string_view{object().name.data()} == "TOWER0");
}

TEST_CASE_METHOD(Bombardment, "RestoreBuildings_Should_PreserveTheSentinelHeightButApplyItsCrossings", "[battle][map]")
{
    Tile * tile = mapTile(field->map, 4, 2);
    REQUIRE(tile);
    tile->flags = board::firstFlatTile;
    tile->feature = 0x50;
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    CHECK(tile->feature == 0x50);
    CHECK(tile->crossings == 0x8001);
    CHECK(board::terrainKind(tile->terrain) == board::buildingTerrain);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_ReplaceTheCollapsedTowerWithItsRuin", "[battle][map]")
{
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "TOWER1");
    CHECK(findDamageable(field->map, 4, 2) == nullptr);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_ClipACollapsingBuildingAtTheMapEdges", "[battle][map]")
{
    tower.name = {"BLOCK0"};
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    const Tile * anchor = mapTile(field->map, 4, 2);
    REQUIRE(anchor);
    REQUIRE(board::terrainKind(anchor->terrain) == board::buildingTerrain);
    blast();
    CHECK(std::string_view{object().name.data()} == "BLOCK1");
    CHECK(board::terrainKind(anchor->terrain) == 1);
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_KeepTheBuildingWithoutAReplacementFootprint", "[battle][map]")
{
    tower.name = {"SHED0"};
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "SHED0");
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_NotDeepenAnOrdinaryBuilding", "[battle][map]")
{
    tower.name = {"HOUSE1"};
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "HOUSE1");
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_SpareBuildingsWithoutADamageRating", "[battle][map]")
{
    tower.damage = 0;
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(std::string_view{object().name.data()} == "TOWER0");
}

TEST_CASE_METHOD(Bombardment, "AdvanceProjectiles_Should_ChipResistanceOnlyBelowTheDamageThreshold", "[battle][map]")
{
    const auto resistance = GENERATE(as<uint8_t>{}, 11, 12, 13);
    CAPTURE(resistance);
    tower.resistance = resistance;
    REQUIRE(restoreBuildings(std::array{tower}, field->map));
    blast();
    CHECK(object().resistance == (resistance == 11 ? 10 : resistance));
}

TEST_CASE_METHOD(Bombardment, "RestoreBuildings_Should_RejectAnUnknownFootprint", "[battle][map]")
{
    tower.name = {"UNKNOWN"};
    CHECK_FALSE(restoreBuildings(std::array{tower}, field->map));
}

TEST_CASE_METHOD(Bombardment, "RestoreBuildings_Should_ReportInsufficientMemory", "[battle][map]")
{
    const test_support::AllocationFailure failure;
    const bool restored = restoreBuildings(std::array{tower}, field->map);
    REQUIRE(failure.triggered());
    CHECK_FALSE(restored);
}

TEST_CASE_METHOD(Bombardment, "RestoreBuildings_Should_AllowAnotherAttemptAfterAnAllocationFailure", "[battle][map]")
{
    const std::array records{tower};
    {
        const test_support::AllocationFailure failure;
        const bool restored = restoreBuildings(records, field->map);
        REQUIRE(failure.triggered());
        REQUIRE_FALSE(restored);
    }
    REQUIRE(restoreBuildings(records, field->map));
    CHECK(findDamageable(field->map, 4, 2) != nullptr);
}

TEST_CASE_METHOD(Bombardment, "RestoreBuildings_Should_RejectATruncatedRecord", "[battle][map]")
{
    constexpr std::array<uint8_t, 3> bytes{1, 0, 'A'};
    Reader reader{.p = bytes.data(), .left = bytes.size()};
    CHECK_FALSE(restoreBuildings(&reader, field->map));
}
