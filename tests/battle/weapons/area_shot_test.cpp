#include "fl/battle.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_HitUnitAtCentre_If_ShellLands", "[battle][weapons]")
{
    land(Missile::None).area = 10;
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_SpareDistantUnits_If_ShellLands", "[battle][weapons]")
{
    land(Missile::None).area = 10;
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}
