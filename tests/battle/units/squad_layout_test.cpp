#include "fl/battle/geometry.hpp"
#include "fl/battle/limits.hpp"
#include "fl/battle/squad_layout.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE("PositionSquadMembers_Should_KeepAnEastFacingSquadOnTheSameRow", "[battle][unit]")
{
    Random random{};
    Unit squad{.position = {.facing = 2}, .flags = unit_flag::squad};
    positionSquadMembers(squad, CosmeticRandom{random});
    CHECK(memberOffset(squad, board::squadLeader).y == -8);
}

TEST_CASE("MemberOffset_Should_PlaceTheSquadLeaderOnTheLeftOfTheFormation", "[battle][unit]")
{
    struct Facing
    {
        int direction;
        Pixel offset;
    };
    const auto example = GENERATE(Facing{0, {-16, 0}},
                                  Facing{1, {-8, -4}},
                                  Facing{2, {0, -8}},
                                  Facing{3, {8, -4}},
                                  Facing{4, {16, 0}},
                                  Facing{5, {8, 4}},
                                  Facing{6, {0, 8}},
                                  Facing{7, {-8, 4}});
    CAPTURE(example.direction);
    Unit squad{.flags = unit_flag::squad};
    squad.position.facing = example.direction;
    const auto offset = memberOffset(squad, board::squadLeader);
    CHECK(offset.x == example.offset.x);
    CHECK(offset.y == example.offset.y);
}

TEST_CASE("MemberOffset_Should_FollowTheCurrentFacing_If_TheSquadIsRotatingInPlace", "[battle][unit]")
{
    Unit squad{.flags = unit_flag::squad};
    squad.position.facing = 2;
    squad.route.inPlace = true;
    squad.route.rotating = true;
    squad.route.facing = 1;
    CHECK(memberOffset(squad, board::squadLeader).x == -8);
}

TEST_CASE("MemberOffset_Should_UseTheFinalFacing_If_TheSquadHasStoppedRotating", "[battle][unit]")
{
    Unit squad{.flags = unit_flag::squad};
    squad.position.facing = 2;
    squad.route.inPlace = true;
    squad.route.facing = 1;
    CHECK(memberOffset(squad, board::squadLeader).x == 0);
}

TEST_CASE("MemberOffset_Should_FaceTheTransportDuringTransfer", "[battle][unit]")
{
    Unit squad{.flags = unit_flag::squad};
    squad.position.facing = 0;
    squad.transferAction = 4;
    CHECK(memberOffset(squad, board::squadLeader).x == 16);
}
