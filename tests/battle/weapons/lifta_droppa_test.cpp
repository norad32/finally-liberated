#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalog.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_KillVictim_If_LiftedUnitFalls", "[battle][weapons]")
{
    land(lifta).lift = true;
    battle->shots.front().collision = -1;
    resolve();
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_KillUnitBelow_If_LiftedUnitFallsOnIt", "[battle][weapons]")
{
    land(lifta).lift = true;
    battle->shots.front().collision = 0;
    resolve();
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_KillWholeSquadBelow_If_LiftedUnitFallsOnIt",
                 "[battle][weapons]")
{
    const UnitType infantry{.price = 100, .flags = unit_type_flag::infantry};
    Unit & squad = add(infantry, 0, target->position);
    squad.flags |= unit_flag::squad;
    squad.memberDelays = {1, 1, 1, 1, 1};
    land(lifta).lift = true;
    battle->shots.front().collision = session->unitIndex(squad);
    resolve();
    resolve();
    CHECK((squad.flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_LeaveWreckWhereFallEnds_If_VehicleIsLifted",
                 "[battle][weapons]")
{
    // Two 15-pixel steps cover most of the 32 pixels to the next column.
    target->position = {.x = 9, .y = 14};
    Projectile & lift = land(lifta);
    lift.lift = true;
    lift.collision = -1;
    lift.cell = {.x = 10, .y = 14};

    for (int i = 0; (i < 10) && !destroyed(); i++)
    {
        advanceProjectiles(*game, 100);
    }

    REQUIRE(battle->fallenCount == 1);
    CHECK(battle->fallen.front().x == (10 * board::tilePixels) - 30);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_SpareTarget_If_LiftaBeamMisses", "[battle][weapons]")
{
    land(lifta).missedBeam = true;
    resolve();
    CHECK(battle->shotCount == 0);
    CHECK_FALSE(destroyed());
}
