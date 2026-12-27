#include "battle/weapons/launch.hpp"
#include "fl/audio/battle_sound.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <new>
#include <string>

namespace
{

struct Volley
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};
    UnitType type{.shield_mode = 4, .limit = 5};
    Weapon weapon{};
    static constexpr auto intercepted = combat::ImpactResult::Intercepted;
    static constexpr auto penetrated = combat::ImpactResult::Penetrated;

    Volley()
    {
        REQUIRE(game);
        game->session.battle = std::make_unique<Battle>();
        game->session.count = 1;
        game->session.units.front() = Unit{.unitType = &type, .capacity = 2, .flags = unit_flag::shielded};
        game->rng.counter = 1;
        game->options.effects = 0;
        battle_sound::listen(*game);
        battle_effects::listen(*game);
    }

    Projectile & launch(combat::ImpactResult result, int delay)
    {
        auto & battle = *game->session.battle;
        auto & shot = battle.shots.at(battle.shot_count++);
        shot = Projectile{.weapon = &weapon, .remaining = delay, .sheet = -1};
        shot.land(result);
        return shot;
    }

    void launchAnimated(int delay, int steps)
    {
        auto & shot = launch(penetrated, delay);
        shot.sheet = 0;
        shot.steps = steps;
        game->session.battle->timing.missiles.front().flight.front() = {.ms = {10}, .count = 1};
    }

    [[nodiscard]] std::string events(int elapsed) const
    {
        static std::string draws;
        draws.clear();
        game->rng.observe = [](const char * site, uint32_t, uint32_t, int)
        {
            draws += site;
            draws += ';';
        };
        advanceProjectiles(game.get(), elapsed);
        game->rng.observe = nullptr;
        return draws;
    }
};

} // namespace

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ResolveLastMountFirst_If_HitsAreSimultaneous", "[battle][projectiles]")
{
    launch(penetrated, 10);
    launch(intercepted, 10);
    CHECK(events(10) == "next_seeded:1;shield_hit:1;critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_PreserveHitOrder_If_MiddleShotExpiresEarly", "[battle][projectiles]")
{
    launch(intercepted, 20);
    launch(combat::ImpactResult::None, 10);
    launch(penetrated, 20);
    REQUIRE(events(10).empty());
    CHECK(events(10) == "critical_hit:1;critical_hit:2;next_seeded:1;shield_hit:1;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_DelayFirstImpact_If_FlightStartsWithoutDelay", "[battle][projectiles]")
{
    launchAnimated(0, 2);
    REQUIRE(events(100).empty());
    REQUIRE(events(9).empty());
    CHECK(events(1) == "critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ApplyOverrunToFlight_If_LaunchWasDelayed", "[battle][projectiles]")
{
    launchAnimated(5, 3);
    REQUIRE(events(24).empty());
    CHECK(events(1) == "critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_SkipImpact_If_TargetIsDestroyed", "[battle][projectiles]")
{
    game->session.units.front().flags |= unit_flag::destroyed;
    launch(penetrated, 5);
    CHECK(events(5).empty());
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ResolveHitOnlyOnce", "[battle][projectiles]")
{
    launch(penetrated, 10);
    REQUIRE(events(10) == "critical_hit:1;critical_hit:2;");
    CHECK(events(10).empty());
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_RequestShieldSoundBeforeShieldRoll", "[battle][feedback]")
{
    static std::string trace;
    trace.clear();
    game->options.effects = 57;
    game->observeSample = [](const char * site, int, int, int) { trace += std::string{"play:"} + site + ';'; };
    game->rng.observe = [](const char * site, uint32_t, uint32_t, int) { trace += std::string{"roll:"} + site + ';'; };
    launch(intercepted, 10);
    advanceProjectiles(game.get(), 10);
    CHECK(trace == "roll:shield_sound:1;play:shield_sound:1;roll:next_seeded:1;roll:shield_hit:1;");
}
