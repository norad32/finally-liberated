#include "battle/movement/motion.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/unit.hpp"
#include "fl/runtime.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Skirmish, "RotateSelected_Should_RotateInPlace", "[battle][motion]")
{
    rotateSelected(*session, 3);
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
