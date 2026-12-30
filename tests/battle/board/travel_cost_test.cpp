#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Crossing : test_support::Patrol
{
    Unit * scout = &session->units.front();

    Crossing() { scout->movementPoints = 2; }

    Tile & tile(int x, int y)
    {
        Tile * result = mapTile(session->map, x, y);
        REQUIRE(result);
        return *result;
    }

    bool reachable() { return withinMovement(*session, 4, 0); }
};

} // namespace

TEST_CASE_METHOD(Crossing,
                 "WithinMovement_Should_RejectCrossing_If_DestinationDoesNotAllowEntryFromWest",
                 "[battle][travel_cost]")
{
    const unsigned direction = GENERATE(2U, 6U);
    CAPTURE(direction);
    crossing().crossings = static_cast<uint16_t>(1U << direction);
    CHECK(reachable() == (direction == 6));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_RequireTheDepartureEdgeToOpenTowardsTheDestination", "[battle][travel_cost]")
{
    const unsigned direction = GENERATE(2U, 6U);
    CAPTURE(direction);
    tile(2, 0).crossings = static_cast<uint16_t>(1U << direction);
    CHECK(reachable() == (direction == 2));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_AcceptEitherDiagonalCrossingBit", "[battle][travel_cost]")
{
    const unsigned direction = GENERATE(0U, 1U, 2U, 7U, 8U, 9U);
    CAPTURE(direction);
    tile(2, 0).crossings = static_cast<uint16_t>(1U << direction);
    CHECK(withinMovement(*session, 3, 0) == ((direction == 1) || (direction == 8)));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_RequireBothConnectingEdgesOnEachFlank", "[battle][travel_cost]")
{
    const int row = GENERATE(0, 1);
    const int edges = GENERATE(1, 2, 3);
    CAPTURE(row, edges);
    const unsigned back = row == 0 ? 1U << 5U : 1U << 7U;
    const unsigned across = row == 0 ? 1U << 3U : 1U << 1U;
    tile(3, row).crossings = static_cast<uint16_t>((edges == 1 ? 0U : back) | (edges == 2 ? 0U : across));
    CHECK(reachable() == (edges == 3));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_ChargeDifficultGroundByUnitClass", "[battle][travel_cost]")
{
    struct Cost
    {
        uint32_t flags;
        int points;
    };
    const auto cost = GENERATE(Cost{unit_type_flag::infantry, 3},
                               Cost{unit_type_flag::vehicle, 4},
                               Cost{0x70U, 2},
                               Cost{0x80U, 4},
                               Cost{unit_type_flag::vehicle | unit_type_flag::lowCost, 1});
    const int difference = GENERATE(-1, 0, 1);
    CAPTURE(cost.flags, difference);
    infantry.flags = cost.flags;
    crossing().terrain = board::difficultTerrain;
    scout->movementPoints = cost.points + difference;
    CHECK(reachable() == (difference >= 0));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_IgnoreSealsAndCrossingsForFlyersExceptAtFullHeight", "[battle][travel_cost]")
{
    const int height = GENERATE(0, 0xe0, 0xf0);
    CAPTURE(height);
    infantry.flags = unit_type_flag::flyer;
    scout->flags |= unit_flag::flyer;
    scout->movementPoints = 1;
    crossing() = {.terrain = board::impassableTerrain, .feature = static_cast<uint8_t>(height), .crossings = 1, .sealed = true};
    CHECK(reachable() == (height < 0xf0));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_AllowOnlyTitansToCrossABarrage", "[battle][travel_cost]")
{
    const bool titan = GENERATE(false, true);
    const int points = GENERATE(2, 3, 4);
    CAPTURE(titan, points);
    infantry.flags = titan ? 0x70U : unit_type_flag::vehicle;
    crossing().terrain = board::barrageTerrain;
    scout->movementPoints = points;
    CHECK(reachable() == (titan && (points >= 3)));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_AllowOnlyTitansBesideABarrage", "[battle][travel_cost]")
{
    const bool titan = GENERATE(false, true);
    CAPTURE(titan);
    infantry.flags = titan ? 0x70U : unit_type_flag::vehicle;
    tile(5, 0).terrain = board::barrageTerrain;
    CHECK(reachable() == titan);
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_BlockATitanBesideAnOrdinaryImpassableTile", "[battle][travel_cost]")
{
    infantry.flags = 0x70U;
    tile(5, 0).terrain = board::impassableTerrain;
    CHECK_FALSE(reachable());
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_AllowOnlyNarrowVehiclesToSqueezePastInfantry", "[battle][travel_cost]")
{
    const bool wide = GENERATE(false, true);
    CAPTURE(wide);
    infantry.flags = unit_type_flag::vehicle;
    if (wide)
    {
        infantry.flags |= unit_type_flag::wide;
        infantry.footprintByFacing.fill(2);
        infantry.combinedFootprint = 2;
    }
    const UnitType squad{.flags = unit_type_flag::infantry};
    session->count = 2;
    Unit & neighbour = session->units.at(1);
    neighbour.unitType = &squad;
    neighbour.position = {.x = 5, .y = 0};
    CHECK(reachable() == !wide);
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_ReserveAnEntireWideVehiclesNextStep", "[battle][travel_cost]")
{
    const bool inTransit = GENERATE(false, true);
    const int column = GENERATE(4, 6);
    CAPTURE(inTransit, column);
    UnitType tank{.flags = unit_type_flag::vehicle | unit_type_flag::wide};
    tank.footprintByFacing.fill(0x40);
    tank.combinedFootprint = 0x40;
    session->count = 2;
    Unit & neighbour = session->units.at(1);
    neighbour.unitType = &tank;
    neighbour.position = {.x = 6, .y = 1};
    neighbour.flags = inTransit ? unit_flag::inTransit : 0;
    neighbour.route.next = {.x = 6, .y = 0};
    scout->position = {.x = column, .y = -1};
    CHECK(withinMovement(*session, column, 0) == !inTransit);
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_IgnoreFullHeightMapEdgesBesideAVehicle", "[battle][travel_cost]")
{
    const int height = GENERATE(0, 0xe0, 0xf0);
    CAPTURE(height);
    infantry.flags = unit_type_flag::vehicle;
    tile(5, 0) = {.terrain = board::impassableTerrain, .feature = static_cast<uint8_t>(height)};
    CHECK(reachable() == (height == 0xf0));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_LeaveTheFirstColumnFreeBesideAReservedTile", "[battle][travel_cost]")
{
    const int column = GENERATE(0, 1);
    CAPTURE(column);
    UnitType tank{.flags = unit_type_flag::vehicle | unit_type_flag::wide};
    tank.footprintByFacing.fill(0x40);
    tank.combinedFootprint = 0x40;
    session->count = 2;
    Unit & neighbour = session->units.at(1);
    neighbour.unitType = &tank;
    neighbour.position = {.x = column + 2, .y = 1};
    neighbour.flags = unit_flag::inTransit;
    neighbour.route.next = {.x = column + 2, .y = 0};
    scout->position = {.x = column + 1, .y = 0};
    CHECK(withinMovement(*session, column, 0) == (column == 0));
}

TEST_CASE_METHOD(Crossing, "WithinMovement_Should_CheckEveryFacingOfAWideUnitAgainstSealedTiles", "[battle][travel_cost]")
{
    const int direction = GENERATE(0, 1, 2, 3, 4, 5, 6, 7);
    CAPTURE(direction);
    infantry.flags = unit_type_flag::vehicle | unit_type_flag::wide;
    infantry.footprintByFacing.at(1) = 0x02;
    infantry.footprintByFacing.at(5) = 0x20;
    infantry.combinedFootprint = 0x22;
    const auto flank = board::adjacent({.x = 4, .y = 0}, direction);
    tile(flank.x, flank.y).sealed = true;
    CHECK(reachable() == ((direction != 1) && (direction != 5)));
}
