#include "fl/battle/contact.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace
{

struct Neighbours
{
    UnitType flyer{.flags = unit_type_flag::flyer};
    UnitType vehicle{.flags = unit_type_flag::vehicle};
    UnitType large{.flags = unit_type_flag::vehicle | unit_type_flag::wide, .footprintByFacing = {1}};
    Unit attacker{.unitType = &vehicle, .position = {.x = 6, .y = 6}};
    Unit defender{.unitType = &vehicle, .position = {.x = 8, .y = 6}, .armyIndex = 1};
};

struct TileOffset
{
    int x;
    int evenRow;
    int oddRow;
};

} // namespace

TEST_CASE_METHOD(Neighbours, "InContact_Should_ReachEveryAdjacentTile", "[battle][occupancy]")
{
    const int column = GENERATE(6, 7);
    const auto tile = GENERATE(TileOffset{0, -1, -1},
                               TileOffset{1, 0, -1},
                               TileOffset{2, 0, 0},
                               TileOffset{1, 1, 0},
                               TileOffset{0, 1, 1},
                               TileOffset{-1, 1, 0},
                               TileOffset{-2, 0, 0},
                               TileOffset{-1, 0, -1});
    CAPTURE(column, tile.x, tile.evenRow, tile.oddRow);
    attacker.position.x = column;
    defender.position = {.x = column + tile.x, .y = 6 + (column == 6 ? tile.evenRow : tile.oddRow)};
    CHECK(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_ReachTheSecondRingOnlyForALargeAttacker", "[battle][occupancy]")
{
    const auto tile = GENERATE(TileOffset{0, -2, -2},
                               TileOffset{1, -1, -2},
                               TileOffset{2, -1, -1},
                               TileOffset{3, 0, -1},
                               TileOffset{4, 0, 0},
                               TileOffset{3, 1, 0},
                               TileOffset{2, 1, 1},
                               TileOffset{1, 2, 1},
                               TileOffset{0, 2, 2},
                               TileOffset{-1, 2, 1},
                               TileOffset{-2, 1, 1},
                               TileOffset{-3, 1, 0},
                               TileOffset{-4, 0, 0},
                               TileOffset{-3, 0, -1},
                               TileOffset{-2, -1, -1},
                               TileOffset{-1, -1, -2});
    const int column = GENERATE(6, 7);
    CAPTURE(column, tile.x, tile.evenRow, tile.oddRow);
    attacker.position.x = column;
    defender.position = {.x = column + tile.x, .y = 6 + (column == 6 ? tile.evenRow : tile.oddRow)};
    REQUIRE_FALSE(inContact(attacker, defender));
    attacker.unitType = &large;
    CHECK(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_ReachTheNearSideOfALargeDefender", "[battle][occupancy]")
{
    large.footprintByFacing.front() = 0x40;
    defender.unitType = &large;
    defender.position.x = 10;
    CHECK(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_RequireTheOpposingArmyEvenWhenTheOrksAttack", "[battle][occupancy]")
{
    const int side = GENERATE(0, 1);
    const int opponent = GENERATE(0, 1);
    CAPTURE(side, opponent);
    attacker.armyIndex = side;
    defender.armyIndex = opponent;
    CHECK(inContact(attacker, defender) == (side != opponent));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_RejectAttackersAlreadyFightingOrInactive", "[battle][occupancy]")
{
    attacker.flags = GENERATE(unit_flag::destroyed, unit_flag::embarked, unit_flag::inCloseCombat);
    CAPTURE(attacker.flags);
    CHECK_FALSE(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_RejectInactiveDefenders", "[battle][occupancy]")
{
    defender.flags = GENERATE(unit_flag::destroyed, unit_flag::embarked);
    CAPTURE(defender.flags);
    CHECK_FALSE(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_RejectStrikeCraftEvenAtLowAltitude", "[battle][occupancy]")
{
    flyer.flags |= unit_type_flag::strikeCraft;
    attacker.unitType = &flyer;
    attacker.flags = unit_flag::flyer | unit_flag::strikeCraft;
    CHECK_FALSE(inContact(attacker, defender));
}

TEST_CASE_METHOD(Neighbours, "InContactAt_Should_CheckTheProposedAltitudeOfAFlyer", "[battle][occupancy]")
{
    attacker.unitType = &flyer;
    attacker.flags = unit_flag::flyer;
    attacker.altitude = 32;
    const int altitude = GENERATE(15, 16, 17);
    CAPTURE(altitude);
    CHECK(inContactAt(attacker, defender, altitude) == (altitude <= 16));
}

TEST_CASE_METHOD(Neighbours, "InContact_Should_ReachAFlyingTargetUpToOneElevationStep", "[battle][occupancy]")
{
    defender.unitType = &flyer;
    defender.flags = unit_flag::flyer;
    defender.altitude = GENERATE(15, 16, 17);
    CAPTURE(defender.altitude);
    CHECK(inContact(attacker, defender) == (defender.altitude <= 16));
}
