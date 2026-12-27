#include "battle/weapons/vortex_missile.hpp"
#include "fl/battle.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "support/impact.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

TEST_CASE_METHOD(test_support::Impact, "VortexDamage_Should_DestroyEveryoneInside", "[battle][weapons]")
{
    makeSquad();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(members() == 0);
}

TEST_CASE_METHOD(test_support::Impact, "VortexDamage_Should_LeaveNoBodies", "[battle][weapons]")
{
    makeSquad();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(battle->fallen_count == 0);
}

TEST_CASE_METHOD(test_support::Impact, "VortexDamage_Should_SpareUnitsOutside", "[battle][weapons]")
{
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK((shooter->flags & unit_flag::destroyed) == 0U);
}

TEST_CASE_METHOD(test_support::Impact, "VortexDamage_Should_WearDownTitan", "[battle][weapons]")
{
    makeTitan();
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(((target->damage > 0) && !destroyed()));
}

TEST_CASE_METHOD(test_support::Impact, "VortexDamage_Should_DestroyTitan_If_HullIsSpent", "[battle][weapons]")
{
    makeTitan();
    target->damage = 9;
    combat_effects::vortexDamage(*game, {.weapon = &gun, .center = target->position});
    CHECK(destroyed());
}
