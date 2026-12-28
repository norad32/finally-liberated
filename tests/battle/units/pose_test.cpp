#include "fl/battle/pose.hpp"
#include "fl/battle/unit.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("UnitFrame_Should_StayEntrenched_If_SquadFires", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad, .entrenched = true};
    CHECK(unitFrame(unit) == 0x1022);
}

TEST_CASE("UnitFrame_Should_ShowFiringPose_If_SquadStandsInTheOpen", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad};
    CHECK(unitFrame(unit) == 0x22);
}

TEST_CASE("UnitFrame_Should_ShowOldHeading_If_VehicleRotates", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .route = {.heading = 5, .rotating = true}};
    CHECK(unitFrame(unit) == 5);
}

TEST_CASE("UnitFrame_Should_BeEmpty_If_SquadIsAboard", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .flags = unit_flag::squad, .embarkedPose = true};
    CHECK(unitFrame(unit) == 0);
}
