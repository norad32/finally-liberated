#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deployment.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/region.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/allocation_failure.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace
{

// Two positions at the same depth. Ties go to the northern one.
struct DeploymentChoice
{
    std::unique_ptr<Battlefield> battlefield = std::make_unique<Battlefield>();
    UnitType infantry{.flags = unit_type_flag::infantry};
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&infantry}};
    Weapon weapon{.range = 5, .rateOfFire = 1};
    UnitType vehicle{.flags = unit_type_flag::vehicle};

    DeploymentChoice()
    {
        battlefield->flags = session_flag::quickBattle;
        battlefield->scenario = 0x1200;
        battlefield->armies.front().cards.front() = &card;
        battlefield->count = 1;
        battlefield->units.front().unitType = &infantry;
        battlefield->units.front().position.y = -2;
        Map & map = battlefield->map;
        map.width = 70;
        map.height = 78;
        map.tiles.allocate(size_t{70} * 78);
        REQUIRE(map.tiles);
        std::ranges::fill(map.tiles.view(), Tile{.sealed = true});
    }

    void offer(int row, int terrain) const
    {
        Tile * tile = mapTile(battlefield->map, 10, row);
        REQUIRE(tile);
        *tile = Tile{.terrain = static_cast<uint8_t>(terrain)};
    }

    [[nodiscard]] int chosenRow() const
    {
        REQUIRE(deployArmy(*battlefield, 0));
        const Position chosen = battlefield->units.front().position;
        REQUIRE(chosen.x == 10);
        return chosen.y;
    }

    [[nodiscard]] int defend(int owner, int distance, bool quickBattle) const
    {
        offer(19, board::buildingTerrain);
        offer(20, board::openTerrain);
        battlefield->flags = quickBattle ? session_flag::quickBattle : 0;
        Region & region = quickBattle ? battlefield->quickBattleRegion : battlefield->regions.front();
        region.objectiveCount = 1;
        region.objectives.front() = {10, static_cast<uint32_t>(20 + distance)};
        battlefield->objectiveOwner.front() = owner;
        return chosenRow();
    }

    void arm()
    {
        infantry.count = 1;
        infantry.weapon.front() = &weapon;
        infantry.weaponsInSlot.front() = 1;
        offer(12, board::difficultTerrain);
        offer(48, board::difficultTerrain);
    }

    Unit & enemy(int column, int row)
    {
        Unit & unit = battlefield->units.at(battlefield->count++);
        unit.unitType = &vehicle;
        unit.armyIndex = 1;
        unit.position = {.x = column, .y = row};
        return unit;
    }
};

} // namespace

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_AllowAnotherAttemptAfterRunningOutOfMemory", "[battle][ai]")
{
    offer(19, board::openTerrain);
    const Position before = battlefield->units.front().position;
    const test_support::AllocationFailure failure;
    const bool placed = deployArmy(*battlefield, 0);
    REQUIRE(failure.triggered());
    CHECK_FALSE(placed);
    CHECK(sameTile(battlefield->units.front().position, before));
    CHECK(chosenRow() == 19);
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_FavourEachCloserBandAroundAnEnemyObjective", "[battle][ai]")
{
    const int distance = GENERATE(4, 5, 6, 9, 10, 11, 14, 15, 16);
    CAPTURE(distance);
    const bool closerBand = (distance == 5) || (distance == 10) || (distance == 15);
    CHECK(defend(1, distance, true) == (closerBand ? 20 : 19));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_DiscountDistantFriendlyObjectivesOnlyInQuickBattle", "[battle][ai]")
{
    const int distance = GENERATE(5, 10, 15);
    const bool quickBattle = GENERATE(false, true);
    CAPTURE(distance, quickBattle);
    CHECK(defend(0, distance, quickBattle) == (quickBattle && (distance > 5) ? 19 : 20));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_PreferBuildings", "[battle][ai]")
{
    const int terrain =
        GENERATE(board::openTerrain, board::buildingTerrain, board::difficultTerrain, board::impassableToVehicles);
    CAPTURE(terrain);
    offer(19, board::openTerrain);
    offer(20, terrain);
    CHECK(chosenRow() == (terrain == board::openTerrain ? 19 : 20));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_IgnoreHiddenEnemies", "[battle][ai]")
{
    const bool visible = GENERATE(false, true);
    CAPTURE(visible);
    arm();
    enemy(10, visible ? 51 : 56);
    CHECK(chosenRow() == (visible ? 48 : 12));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_CountEveryVisibleTileOfALargeEnemy", "[battle][ai]")
{
    const bool wide = GENERATE(false, true);
    CAPTURE(wide);
    arm();
    vehicle.flags |= unit_type_flag::wide;
    vehicle.footprintByFacing.front() = 1;
    enemy(10, 14).position.facing = 4;
    enemy(10, 51).position.facing = wide ? 0 : 4;
    CHECK(chosenRow() == (wide ? 48 : 12));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_CountOnlyTheOnMapPartOfAFlankingVehicle", "[battle][ai]")
{
    arm();
    vehicle.flags |= unit_type_flag::wide;
    vehicle.footprintByFacing.front() = 0x40;
    enemy(10, 14).position.facing = 4;
    enemy(0, 48);
    CHECK(chosenRow() == 12);
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_IgnoreAParkedOrDestroyedEnemy", "[battle][ai]")
{
    const bool parked = GENERATE(false, true);
    CAPTURE(parked);
    arm();
    if (parked)
    {
        weapon.range = 16;
        enemy(10, 51);
        enemy(10, -2);
    }
    else
    {
        enemy(10, 51).flags |= unit_flag::destroyed;
    }
    CHECK(chosenRow() == (parked ? 48 : 12));
}

TEST_CASE_METHOD(DeploymentChoice, "DeployArmy_Should_StopRewardingSightAfterTheSecondEnemy", "[battle][ai]")
{
    const int count = GENERATE(0, 1, 2);
    CAPTURE(count);
    arm();
    for (int i = 0; i < count; i++)
    {
        enemy(10, 13 + i);
    }
    for (int i = 0; i <= count; i++)
    {
        enemy(10, 49 + i);
    }
    CHECK(chosenRow() == (count < 2 ? 48 : 12));
}
