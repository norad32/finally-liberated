#include "fl/battle/deployment_zones.hpp"
#include "fl/surface.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <vector>

namespace
{

constexpr int attacker = 0;
constexpr int defender = 1;
constexpr int north = 0;
constexpr int east = 2;
constexpr int south = 4;
constexpr int west = 6;

struct ZoneRecord
{
    int x;
    int y;
    int width;
    int height;
    int facing;
    int limit;

    bool operator==(const ZoneRecord &) const = default;
};

struct Layout
{
    int scenario;
    std::vector<ZoneRecord> zones;
};

bool covers(const Rect & area, int x, int y)
{
    return (x >= area.x) && (y >= area.y) && (x < area.x + area.w) && (y < area.y + area.h);
}

std::vector<ZoneRecord> layout(int scenario, int armyIndex)
{
    std::vector<ZoneRecord> records;

    for (const auto & zone : deploymentZones(scenario, armyIndex).active())
    {
        records.push_back({
            .x = zone.area.x,
            .y = zone.area.y,
            .width = zone.area.w,
            .height = zone.area.h,
            .facing = zone.facing,
            .limit = zone.percentLimit,
        });
    }

    return records;
}

} // namespace

TEST_CASE("DeploymentZones_Should_UseOneMapEdge_If_BattleIsMeetingEngagement", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{0x1100, {{55, 0, 15, 70, west, 100}}},
                                   Layout{0x1200, {{0, 0, 15, 70, east, 100}}},
                                   Layout{0x1300, {{0, 0, 70, 15, south, 100}}},
                                   Layout{0x1400, {{0, 55, 70, 15, north, 100}}});
    CHECK(layout(expected.scenario, attacker) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_UseOppositeMapEdge_If_ArmyDefends", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{0x1100, {{0, 0, 15, 70, east, 100}}},
                                   Layout{0x1200, {{55, 0, 15, 70, west, 100}}},
                                   Layout{0x1300, {{0, 55, 70, 15, north, 100}}},
                                   Layout{0x1400, {{0, 0, 70, 15, south, 100}}});
    CHECK(layout(expected.scenario, defender) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_KeepMapEdge_If_ArmyLeadsAssault", "[battle][deployment]")
{
    CHECK(layout(0x2200, attacker) == std::vector<ZoneRecord>{{0, 0, 15, 70, east, 100}});
}

TEST_CASE("DeploymentZones_Should_WidenZone_If_ArmyDefendsAgainstAssault", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{0x2100, {{0, 0, 45, 70, east, 100}}},
                                   Layout{0x2200, {{25, 0, 45, 70, west, 100}}},
                                   Layout{0x2300, {{0, 25, 70, 45, north, 100}}},
                                   Layout{0x2400, {{0, 0, 70, 45, south, 100}}});
    CHECK(layout(expected.scenario, defender) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_AddTwoLimitedFlanks_If_ArmyLeadsFlankAttack", "[battle][deployment]")
{
    const auto expected =
        GENERATE(Layout{0x3100, {{55, 0, 15, 70, west, 100}, {0, 0, 20, 10, south, 25}, {0, 60, 20, 10, north, 25}}},
                 Layout{0x3200, {{0, 0, 15, 70, east, 100}, {50, 0, 20, 10, south, 25}, {50, 60, 20, 10, north, 25}}},
                 Layout{0x3300, {{0, 0, 70, 15, south, 100}, {0, 50, 10, 20, west, 25}, {60, 50, 10, 20, east, 25}}},
                 Layout{0x3400, {{0, 55, 70, 15, north, 100}, {0, 0, 10, 20, west, 25}, {60, 0, 10, 20, east, 25}}});
    CHECK(layout(expected.scenario, attacker) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_ExcludeCorners_If_ArmyDefendsAgainstFlankAttack", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{0x3100, {{0, 10, 15, 50, east, 100}}},
                                   Layout{0x3200, {{55, 10, 15, 50, west, 100}}},
                                   Layout{0x3300, {{10, 55, 50, 15, north, 100}}},
                                   Layout{0x3400, {{10, 0, 50, 15, south, 100}}});
    CHECK(layout(expected.scenario, defender) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_KeepMapEdge_If_ArmyAttacksInRelief", "[battle][deployment]")
{
    CHECK(layout(0x4200, attacker) == std::vector<ZoneRecord>{{0, 0, 15, 70, east, 100}});
}

TEST_CASE("DeploymentZones_Should_AddLimitedCentre_If_ArmyDefendsInRelief", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{0x4100, {{0, 0, 15, 70, east, 85}, {25, 25, 20, 20, east, 25}}},
                                   Layout{0x4200, {{55, 0, 15, 70, west, 85}, {25, 25, 20, 20, west, 25}}},
                                   Layout{0x4300, {{0, 55, 70, 15, north, 85}, {25, 25, 20, 20, north, 25}}},
                                   Layout{0x4400, {{0, 0, 70, 15, south, 85}, {25, 25, 20, 20, south, 25}}});
    CHECK(layout(expected.scenario, defender) == expected.zones);
}

TEST_CASE("DeploymentZones_Should_UseMapEdge_If_BattleIsCampaignRegion", "[battle][deployment]")
{
    const auto expected = GENERATE(Layout{800, {{0, 0, 15, 70, east, 100}}},
                                   Layout{809, {{55, 0, 15, 70, west, 100}}},
                                   Layout{810, {{0, 0, 70, 15, south, 100}}},
                                   Layout{811, {{0, 55, 70, 15, north, 100}}});
    CHECK(layout(expected.scenario, attacker) == expected.zones);
}

TEST_CASE("Contains_Should_AcceptFirstAndLastTile", "[battle][deployment]")
{
    const auto zones = deploymentZones(0x4200, defender);
    CHECK(zones.contains(25, 25));
    CHECK(zones.contains(44, 44));
}

TEST_CASE("Contains_Should_RejectTilesJustOutsideZone", "[battle][deployment]")
{
    const auto zones = deploymentZones(0x4200, defender);
    CHECK_FALSE(zones.contains(24, 25));
    CHECK_FALSE(zones.contains(25, 24));
    CHECK_FALSE(zones.contains(45, 44));
    CHECK_FALSE(zones.contains(44, 45));
}

TEST_CASE("Contains_Should_RejectEveryTile_If_NoZoneIsSet", "[battle][deployment]")
{
    CHECK_FALSE(DeploymentZones{}.contains(0, 0));
}

TEST_CASE("Find_Should_ReturnZoneAtTile_If_ArmyHasSeveral", "[battle][deployment]")
{
    const auto zones = deploymentZones(0x3200, attacker);
    const auto * zone = zones.find(50, 60);
    REQUIRE(zone != nullptr);
    CHECK(zone->facing == north);
}

TEST_CASE("DeploymentStrip_Should_CoverWholeMap_If_ArmyHasNoAllies", "[battle][deployment]")
{
    const auto strip = deploymentStrip(east, 0, 1);
    CHECK(covers(strip, 0, 0));
    CHECK(covers(strip, 69, 69));
}

TEST_CASE("DeploymentStrip_Should_SplitRows_If_AlliesStartOnSideEdge", "[battle][deployment]")
{
    const auto strip = deploymentStrip(east, 1, 2);
    CHECK_FALSE(covers(strip, 0, 34));
    CHECK(covers(strip, 0, 35));
    CHECK(covers(strip, 69, 68));
}

TEST_CASE("DeploymentStrip_Should_SplitColumns_If_AlliesStartOnTopOrBottomEdge", "[battle][deployment]")
{
    const auto strip = deploymentStrip(south, 2, 3);
    CHECK_FALSE(covers(strip, 45, 0));
    CHECK(covers(strip, 46, 0));
    CHECK(covers(strip, 67, 69));
}
