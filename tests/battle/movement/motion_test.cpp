#include "battle/movement/motion.hpp"
#include "fl/battle.hpp"
#include "fl/battle/formation.hpp"
#include "fl/battle/phase.hpp"
#include "fl/game.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("UnitFrame_Should_StayDugIn_If_SquadFires", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad, .dugIn = true};
    CHECK(unitFrame(unit) == 0x1022);
}

TEST_CASE("UnitFrame_Should_ShowFiringPose_If_SquadStandsInTheOpen", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .recoil = 0x20, .flags = unit_flag::squad};
    CHECK(unitFrame(unit) == 0x22);
}

TEST_CASE("UnitFrame_Should_ShowOldHeading_If_VehicleTurns", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .route = {.heading = 5, .rotating = true}};
    CHECK(unitFrame(unit) == 5);
}

TEST_CASE("UnitFrame_Should_BeEmpty_If_SquadIsAboard", "[battle][motion]")
{
    const Unit unit{.position = {.facing = 18}, .flags = unit_flag::squad, .embarkedPose = true};
    CHECK(unitFrame(unit) == 0);
}

TEST_CASE_METHOD(test_support::Skirmish, "RotateSelected_Should_RotateInPlace", "[battle][motion]")
{
    map_input::rotateSelected(*session, 3);
    CHECK(board::heading(shooter->position.facing) == 3);
    CHECK(shooter->route.rotating);
    CHECK(shooter->route.inPlace);
    CHECK(battle->phase.is(Phase::Moving));
}

TEST_CASE_METHOD(test_support::Skirmish, "StartWalk_Should_LeaveDugInPosition", "[battle][motion]")
{
    shooter->flags |= unit_flag::squad;
    shooter->dugIn = true;
    shooter->memberDelays.at(4) = 1;
    shooter->route.next = {.x = 10, .y = 9};
    startWalk(*session, *shooter, CosmeticRandom{game->rng}, false, 0);
    CHECK_FALSE(shooter->dugIn);
    CHECK(shooter->members.at(4).walking);
}
