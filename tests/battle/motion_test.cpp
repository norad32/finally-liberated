#include "fl/battle/formation.hpp"
#include "fl/game.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("UnitFrame_Should_KeepCover_If_SquadFires", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad, .covered = true};
    CHECK(unitFrame(&unit) == 0x1022);
}

TEST_CASE("UnitFrame_Should_ShowFiringPose_If_SquadStandsInTheOpen", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad};
    CHECK(unitFrame(&unit) == 0x22);
}
