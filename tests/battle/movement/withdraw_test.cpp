#include "battle/movement/withdraw.hpp"
#include "fl/game.hpp"
#include "support/battle_feedback.hpp"
#include <catch2/catch_test_macros.hpp>

using test_support::BattleFeedback;

TEST_CASE_METHOD(BattleFeedback, "WithdrawUnits_Should_RequestShutdownOnce_If_MotionEnds", "[battle][feedback]")
{
    auto & unit = game->session.units.front();
    unit.position = {.x = 20, .y = 20};
    motionSound(game.get(), &unit);
    samples.clear();
    withdrawUnits(*game);
    withdrawUnits(*game);
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "fade_figure:1", .key = 1015, .volume = 39, .pan = 64});
}

TEST_CASE_METHOD(BattleFeedback, "WithdrawUnits_Should_DeferShutdown_If_SquadMemberIsWalking", "[battle][feedback]")
{
    auto & unit = game->session.units.front();
    unit.squadMemberDelays.front() = 1;
    unit.squadMembers.front().walking = true;
    motionSound(game.get(), &unit);
    samples.clear();
    withdrawUnits(*game);
    CHECK(samples.empty());
}
