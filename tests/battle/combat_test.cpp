#include "fl/game.hpp"
#include "support/battle_feedback.hpp"
#include <catch2/catch_test_macros.hpp>
#include <memory>

namespace
{

struct Crash : test_support::BattleFeedback
{
    std::unique_ptr<UnitArt> art = std::make_unique<UnitArt>();
    Fallen aircraft{.falling_ms = 20, .crashingUnit = 1};

    Crash()
    {
        art->crash = std::make_unique<CrashArt>();
        game->session.units.front().art = art.get();
    }
};

} // namespace

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_PlayExplosionAtTouchdown", "[battle][feedback]")
{
    REQUIRE(combat_effects::advanceCrash(*game, aircraft, 20));
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "death_sound:1", .key = 3029, .volume = 57, .pan = 64});
}

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_StaySilentBeforeTouchdown", "[battle][feedback]")
{
    REQUIRE_FALSE(combat_effects::advanceCrash(*game, aircraft, 19));
    CHECK(samples.empty());
}
