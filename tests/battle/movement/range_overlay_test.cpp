#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/range_overlay.hpp"
#include "fl/battle/state.hpp"
#include "fl/io/catalogue.hpp"
#include "support/patrol.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using test_support::Patrol;

namespace
{

struct FieldOfFire : Patrol
{
    Weapon gun{.range = 2};

    FieldOfFire()
    {
        infantry.count = 1;
        infantry.weapon.front() = &gun;
        session->units.front().shotsRemaining = 1;
        session->battle->rangeOverlay = range_overlay::fieldOfFire;
    }

    [[nodiscard]] bool marked(int x, int y) const
    {
        const Tile * tile = mapTile(session->map, x, y);
        REQUIRE(tile);
        return (tile->feature & 1U) != 0;
    }
};

} // namespace

TEST_CASE_METHOD(FieldOfFire, "UpdateRange_Should_IncludeTheLastTileWithinRange", "[battle][range_overlay]")
{
    REQUIRE(updateRange(*session));
    CHECK(marked(4, 0));
    CHECK(marked(6, 0));
    CHECK_FALSE(marked(8, 0));
}

TEST_CASE_METHOD(FieldOfFire, "UpdateRange_Should_LeaveTheShootersTileUnmarked", "[battle][range_overlay]")
{
    REQUIRE(updateRange(*session));
    CHECK_FALSE(marked(2, 0));
}

TEST_CASE_METHOD(FieldOfFire, "UpdateRange_Should_ExcludeTilesBehindARidge", "[battle][range_overlay]")
{
    crossing().feature = 0x20;
    REQUIRE(updateRange(*session));
    REQUIRE(marked(4, 0));
    CHECK_FALSE(marked(6, 0));
}

TEST_CASE_METHOD(FieldOfFire, "UpdateRange_Should_SwitchToAnAvailableWeaponBank", "[battle][range_overlay]")
{
    session->battle->bank = weapon_bank::secondary;
    REQUIRE(updateRange(*session));
    CHECK(session->battle->bank == weapon_bank::primary);
}

TEST_CASE_METHOD(FieldOfFire, "UpdateRange_Should_KeepTerrainHeightAfterClearingTheFieldOfFire", "[battle][range_overlay]")
{
    crossing().feature = 0x20;
    REQUIRE(updateRange(*session));
    REQUIRE(marked(4, 0));
    session->battle->rangeOverlay = range_overlay::none;
    REQUIRE(updateRange(*session));
    CHECK(crossing().feature == 0x20);
}

TEST_CASE_METHOD(Patrol, "UpdateRange_Should_AvoidRedrawingAnAlreadyClearMap", "[battle][range_overlay]")
{
    CHECK_FALSE(updateRange(*session));
}

TEST_CASE_METHOD(Patrol, "UpdateRange_Should_RefreshTheFieldOfMovement", "[battle][range_overlay]")
{
    session->battle->rangeOverlay = range_overlay::fieldOfMovement;
    REQUIRE(updateRange(*session));
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "UpdateRange_Should_MarkOnlyAffordableTilesInTheFieldOfMovement", "[battle][range_overlay]")
{
    const int points = GENERATE(1, 2, 3);
    CAPTURE(points);
    session->battle->rangeOverlay = range_overlay::fieldOfMovement;
    session->units.front().movementPoints = points;
    REQUIRE(updateRange(*session));
    CHECK(((crossing().feature & 1U) != 0U) == (points >= 2));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_RejectLocationsBeyondTheMap", "[battle][range_overlay]")
{
    const int column = GENERATE(-1, 9);
    CAPTURE(column);
    CHECK_FALSE(withinMovement(*session, column, 0));
}

TEST_CASE_METHOD(Patrol,
                 "WithinMovement_Should_AllowDestination_If_LastStepSpendsRemainingMovementPoints",
                 "[battle][range_overlay]")
{
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_RejectDirectRoute_If_OnePointShort", "[battle][range_overlay]")
{
    session->units.front().movementPoints = 3;
    CHECK_FALSE(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_UseRoadCost_If_RoadCrossesImpassableTerrain", "[battle][range_overlay]")
{
    session->units.front().movementPoints = 3;
    crossing() = Tile{.terrain = board::impassableToFoot, .road = true};
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeImpassableTerrain_If_NoRoadCrossesIt", "[battle][range_overlay]")
{
    crossing().terrain = board::impassableToFoot;
    CHECK_FALSE(withinMovement(*session, 4, 0));
}

TEST_CASE_METHOD(Patrol,
                 "WithinMovement_Should_ExcludeDestination_If_SealedCrossingForcesLongerRoute",
                 "[battle][range_overlay]")
{
    crossing().sealed = true;
    CHECK_FALSE(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_FindDetour_If_DirectCrossingIsSealed", "[battle][range_overlay]")
{
    crossing().sealed = true;
    session->units.front().movementPoints = 6;
    CHECK(withinMovement(*session, 6, 0));
}

TEST_CASE_METHOD(Patrol, "WithinMovement_Should_ExcludeOccupiedDestination", "[battle][range_overlay]")
{
    session->count = 2;
    auto & ally = session->units.at(1);
    ally.unitType = &infantry;
    ally.position = {.x = 4, .y = 0};
    CHECK_FALSE(withinMovement(*session, 4, 0));
}
