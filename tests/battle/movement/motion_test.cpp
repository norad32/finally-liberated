#include "battle/movement/motion.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/movement.hpp"
#include "fl/battle/unit.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Skirmish, "RotateSelected_Should_RotateInPlace", "[battle][motion]")
{
    rotateSelected(*session, 3);
    CHECK(board::heading(shooter->position.facing) == 3);
    CHECK(shooter->route.rotating);
    CHECK(shooter->route.inPlace);
    CHECK(battle->activity.is(BattleActivity::Moving));
}

TEST_CASE_METHOD(test_support::Skirmish, "StartWalk_Should_LeaveEntrenchedPosition", "[battle][motion]")
{
    shooter->flags |= unit_flag::squad;
    shooter->entrenched = true;
    shooter->squadMemberDelays.at(4) = 1;
    shooter->route.next = {.x = 10, .y = 9};
    startWalk(*game, *shooter, false, 0);
    CHECK_FALSE(shooter->entrenched);
    CHECK(shooter->squadMembers.at(4).walking);
}
