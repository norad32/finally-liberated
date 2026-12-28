#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_feedback.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

using test_support::BattleFeedback;

TEST_CASE_METHOD(BattleFeedback, "MixSamples_Should_OutputSilence_If_NoStreamsAreOpen", "[audio][samples]")
{
    std::array<float, 6> stereo{};
    stereo.fill(1.0F);
    mixSamples(game.get(), stereo.data(), 3);
    CHECK(stereo == std::array<float, 6>{});
}

TEST_CASE_METHOD(BattleFeedback, "WeaponSound_Should_RequestBothSamplesInOrder_If_DualWeaponIsPreviewed", "[audio][samples]")
{
    const Weapon weapon{.key = 1073, .sound = 2010};
    weaponSound(game.get(), &weapon, true);
    const std::vector<test_support::Sample> expected{
        {.site = "weapon_sound:1", .key = 2010, .volume = 0, .pan = 64},
        {.site = "weapon_sound:2", .key = 2046, .volume = 0, .pan = 64},
    };
    CHECK(samples == expected);
}

TEST_CASE_METHOD(BattleFeedback, "WeaponSound_Should_StaySilent_If_EffectsAreMuted", "[audio][samples]")
{
    game->options.effects = 0;
    const Weapon weapon{.key = 1073, .sound = 2010};
    weaponSound(game.get(), &weapon, false);
    CHECK(samples.empty());
}

TEST_CASE_METHOD(BattleFeedback, "SelectionSound_Should_UseVoiceLevel_If_EffectsAreMuted", "[audio][samples]")
{
    game->options.effects = 0;
    selectionSound(game.get(), &game->session.units.front(), false);
    REQUIRE(samples.size() == 1);
    CHECK(samples.front().volume == 39);
}

TEST_CASE_METHOD(BattleFeedback, "SelectionSound_Should_SkipVariantDraw_If_VoicesAreMuted", "[audio][samples]")
{
    game->options.voices = 0;
    static bool rolled;
    rolled = false;
    game->random.observe = [](const char *, uint32_t, uint32_t, int) { rolled = true; };
    selectionSound(game.get(), &game->session.units.front(), false);
    CHECK_FALSE(rolled);
}

TEST_CASE_METHOD(BattleFeedback, "WeaponSound_Should_UseEffectsLevel_If_VoicesAreMuted", "[audio][samples]")
{
    game->options.voices = 0;
    const Weapon weapon{.sound = 2010};
    weaponSound(game.get(), &weapon, false);
    REQUIRE(samples.size() == 1);
    CHECK(samples.front().volume == 57);
}
