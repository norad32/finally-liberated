#include "fl/battle/effects.hpp"
#include "fl/battle/unit.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HitUnitAtCentre_If_ShellLands", "[battle][weapons]")
{
    land(shell).area = 10;
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_SpareDistantUnits_If_ShellLands", "[battle][weapons]")
{
    land(shell).area = 10;
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_HitNothing_If_ShellWasDeflectedOffTheMap",
                 "[battle][weapons]")
{
    land(shell).area = 0;
    resolve();
    CHECK(battle->shotCount == 0);
    CHECK(battle->blastCount == 0);
    CHECK_FALSE(destroyed());
}
