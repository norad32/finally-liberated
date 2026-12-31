#include "fl/battle/limits.hpp"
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

TEST_CASE("UnitFrame_Should_ShowOldFacing_If_VehicleRotates", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .route = {.facing = 5, .rotating = true}};
    CHECK(unitFrame(unit) == 5);
}

TEST_CASE("UnitFrame_Should_BeEmpty_If_SquadIsAboard", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 18}, .flags = unit_flag::squad, .embarkedPose = true};
    CHECK(unitFrame(unit) == 0);
}

TEST_CASE("UnitFrame_Should_PreferTheRecallFrameDuringTransfer", "[battle][pose]")
{
    const Unit unit{.flags = unit_flag::squad, .transferAction = 5, .recallFrame = 18};
    CHECK(unitFrame(unit) == 18);
}

TEST_CASE("UnitFrame_Should_ShowTransferBeforeHidingAnEmbarkedSquad", "[battle][pose]")
{
    const Unit unit{.flags = unit_flag::squad, .transferAction = 5, .embarkedPose = true};
    CHECK(unitFrame(unit) == 5);
}

TEST_CASE("UnitFrame_Should_KeepFacingWhileClimbing", "[battle][pose]")
{
    const Unit unit{.flightDelta = 1, .position = {.facing = 7}, .flags = unit_flag::flyer};
    CHECK(unitFrame(unit) == 0x807);
}

TEST_CASE("UnitFrame_Should_KeepFacingWhileDescending", "[battle][pose]")
{
    const Unit unit{.flightDelta = -1, .position = {.facing = 7}, .flags = unit_flag::flyer};
    CHECK(unitFrame(unit) == 0x1007);
}

TEST_CASE("UnitFrame_Should_UseTheIntermediateFacing_If_AWalkingSquadRotates", "[battle][pose]")
{
    const Unit unit{
        .position = {.facing = 2},
        .route = {.facing = 1, .active = true, .rotating = true},
        .flags = unit_flag::squad,
    };
    CHECK(unitFrame(unit) == 17);
}

TEST_CASE("UnitFrame_Should_FollowTheSquadLeaderWhileWalking", "[battle][pose]")
{
    Unit unit{.route = {.active = true}, .flags = unit_flag::squad};
    unit.squadMembers.at(board::squadLeader).action = 19;
    CHECK(unitFrame(unit) == 19);
}

TEST_CASE("UnitFrame_Should_ShowAMovingVehicleFacingItsDestination", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 6}, .route = {.active = true}};
    CHECK(unitFrame(unit) == 22);
}

TEST_CASE("UnitFrame_Should_ApplyEntrenchmentOnlyOnceDuringRecoil", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 2}, .recoil = 0x1020, .flags = unit_flag::squad, .entrenched = true};
    CHECK(unitFrame(unit) == 0x1022);
}

TEST_CASE("UnitFrame_Should_ShowTheEntrenchingActionBeforeTheSquadIsInCover", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 2}, .flags = unit_flag::squad, .entrenching = true};
    CHECK(unitFrame(unit) == 0x804);
}

TEST_CASE("UnitFrame_Should_ShowTheEntrenchedSquadFacingItsTarget", "[battle][pose]")
{
    const Unit unit{.position = {.facing = 2}, .flags = unit_flag::squad, .entrenched = true};
    CHECK(unitFrame(unit) == 0x1002);
}
