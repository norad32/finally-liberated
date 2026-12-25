#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <string>

namespace
{

struct Volley
{
    std::unique_ptr<Game> game = std::make_unique<Game>();
    Battle & battle = *(game->session.battle = std::make_unique<Battle>());
    UnitType type{.shield_mode = 4, .limit = 5};
    Weapon weapon{};
    static constexpr int intercepted = -2;

    Volley()
    {
        game->session.count = 1;
        game->session.units.front() = Unit{.unitType = &type, .capacity = 2, .flags = unit_flag::shielded};
        game->rng.counter = 1;
        game->options.effects = 0;
    }

    Projectile & launch(int hits, int delay)
    {
        auto & shot = battle.shots.at(battle.shot_count++);
        shot = Projectile{.weapon = &weapon, .remaining = delay, .hits = hits, .sheet = -1};
        return shot;
    }

    std::string events(int elapsed)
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
    launch(1, 10);
    launch(intercepted, 10);
    CHECK(events(10) == "next_seeded:1;shield_hit:1;critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_PreserveHitOrder_If_MiddleShotExpiresEarly", "[battle][projectiles]")
{
    launch(intercepted, 20);
    launch(0, 10);
    launch(1, 20);
    REQUIRE(events(10).empty());
    CHECK(events(10) == "critical_hit:1;critical_hit:2;next_seeded:1;shield_hit:1;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_DelayFirstImpact_If_FlightStartsWithoutDelay", "[battle][projectiles]")
{
    auto & shot = launch(1, 0);
    shot.sheet = 0;
    shot.steps = 2;
    battle.missile_length.front().front() = 1;
    battle.missiles.front().front().front().duration = 10;
    REQUIRE(events(100).empty());
    REQUIRE(events(9).empty());
    CHECK(events(1) == "critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ApplyOverrunToFlight_If_LaunchWasDelayed", "[battle][projectiles]")
{
    auto & shot = launch(1, 5);
    shot.sheet = 0;
    shot.steps = 3;
    battle.missile_length.front().front() = 1;
    battle.missiles.front().front().front().duration = 10;
    REQUIRE(events(24).empty());
    CHECK(events(1) == "critical_hit:1;critical_hit:2;");
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_SkipImpact_If_TargetIsDestroyed", "[battle][projectiles]")
{
    game->session.units.front().flags |= unit_flag::destroyed;
    launch(1, 5);
    CHECK(events(5).empty());
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ResolveHitOnlyOnce", "[battle][projectiles]")
{
    launch(1, 10);
    REQUIRE(events(10) == "critical_hit:1;critical_hit:2;");
    CHECK(events(10).empty());
}
