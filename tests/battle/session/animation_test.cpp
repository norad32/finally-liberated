#include "fl/game.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE_METHOD(test_support::TwoUnits, "PollGame_Should_StartRecoilWithoutSpendingTime", "[battle][animation]")
{
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    shooter->recoil = 0x20;
    shooter->recoilTime = 500;
    shooter->recoilPending = true;
    pollGame(game.get(), 10);
    CHECK(shooter->recoilTime == 500);
    pollGame(game.get(), 20);
    CHECK(shooter->recoilTime < 500);
}

TEST_CASE_METHOD(test_support::TwoUnits, "PollGame_Should_CloseBattle_If_LastUnitDiesDuringReview", "[battle][animation]")
{
    game->root = FL_TEST_DIRECTORY;
    game->screen = Screen::Battle;
    game->timers.schedule(battle->animation, battle, 10, 0);
    session->armyCount = 2;
    session->currentPlayer = session->viewer = 1;
    session->review = 1;
    session->selected = 1;
    target->detached = true;
    target->flags |= unit_flag::destroyed;
    battle->activity.finishUnit(1);
    pollGame(game.get(), 100);
    CHECK(session->battle == nullptr);
}
