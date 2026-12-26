#include "fl/game.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::Skirmish, "PollGame_Should_StartRecoilWithoutSpendingTime", "[battle][animation]")
{
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    shooter->recoil = 0x20;
    shooter->recoil_time = 500;
    shooter->recoil_pending = true;
    pollGame(game.get(), 100);
    CHECK(shooter->recoil_time == 500);
    pollGame(game.get(), 200);
    CHECK(shooter->recoil_time < 500);
}

TEST_CASE_METHOD(test_support::Skirmish, "PollGame_Should_CloseBattle_If_LastUnitDiesDuringReview", "[battle][animation]")
{
    game->root = FL_TEST_DIRECTORY;
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    session->army_count = 2;
    session->turn = session->owner = 1;
    session->review = 1;
    session->selected = 1;
    target->detached = true;
    target->flags |= unit_flag::destroyed;
    battle->pending = field_action::complete;
    battle->delay = 1;
    pollGame(game.get(), 100);
    CHECK(session->battle == nullptr);
}
