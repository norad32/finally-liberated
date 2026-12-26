#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "support/battle_feedback.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>
#include <vector>

namespace
{

struct Announcement : test_support::BattleFeedback
{
    Announcement()
    {
        game->screen = Screen::HumanTurn;
        game->session.units.front().target = -1;
        game->session.units.front().movement = 1;
    }
};

} // namespace

TEST_CASE_METHOD(Announcement, "TrainingInput_Should_PlayConfirmationBeforeSelectedVoice", "[battle][feedback]")
{
    trainingInput(game.get(), {.type = EventType::Key, .key = key_code::enter});
    const std::vector<test_support::Sample> expected{
        {.site = "progress_sound:1", .key = 1, .volume = 57, .pan = 64},
        {.site = "progress_sound:1", .key = 2, .volume = 57, .pan = 64},
        {.site = "selection_voice:1", .key = 4020, .volume = 39, .pan = 64},
    };
    CHECK(samples == expected);
}

TEST_CASE_METHOD(Announcement, "TrainingInput_Should_KeepVoiceAudible_If_EffectsAreMuted", "[battle][feedback]")
{
    game->options.effects = 0;
    trainingInput(game.get(), {.type = EventType::Down, .x = 300, .y = 240});
    trainingInput(game.get(), {.type = EventType::Up, .x = 300, .y = 240});
    const std::vector<test_support::Sample> expected{
        {.site = "selection_voice:1", .key = 4020, .volume = 39, .pan = 64},
    };
    CHECK(samples == expected);
}

TEST_CASE_METHOD(Announcement, "TrainingInput_Should_StaySilent_If_ReleasedOutsideButton", "[battle][feedback]")
{
    trainingInput(game.get(), {.type = EventType::Down, .x = 300, .y = 240});
    trainingInput(game.get(), {.type = EventType::Up, .x = 340, .y = 240});
    CHECK(samples.empty());
}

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
