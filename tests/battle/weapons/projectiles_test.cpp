#include "fl/audio/battle_sound.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle_view/effects.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <variant>
#include <vector>

namespace
{

struct Volley
{
    std::unique_ptr<Game> game{new (std::nothrow) Game{}};
    UnitType type{.shieldType = shield_type::kustomForceField, .hits = 5};
    Weapon weapon{};
    static constexpr auto intercepted = combat::ImpactResult::Intercepted;
    static constexpr auto penetrated = combat::ImpactResult::Penetrated;

    Volley()
    {
        REQUIRE(game);
        game->session.battle = std::make_unique<Battle>();
        game->session.count = 1;
        game->session.units.front() = Unit{.unitType = &type, .shields = 2, .flags = unit_flag::multipleHits};
        game->random.counter = 1;
        game->options.effects = 0;
        battle_sound::listen(*game);
        battle_effects::listen(*game);
    }

    Projectile & launch(combat::ImpactResult result, int delay)
    {
        auto & battle = *game->session.battle;
        auto & shot = battle.shots.at(battle.shotCount++);
        shot = Projectile{.weapon = &weapon, .flight = {.remaining = delay, .sheet = -1}};
        shot.land(result);
        return shot;
    }

    void launchAnimated(int delay, int steps)
    {
        auto & shot = launch(penetrated, delay);
        shot.flight.sheet = 0;
        shot.flight.steps = steps;
        game->session.battle->timing.missiles.front().flight.front() = {.ms = {10}, .count = 1};
    }

    [[nodiscard]] std::string events(int elapsed) const
    {
        static std::string draws;
        draws.clear();
        game->random.observe = [](const char * site, uint32_t, uint32_t, int)
        {
            draws += site;
            draws += ';';
        };
        advanceProjectiles(*game, elapsed);
        game->random.observe = nullptr;
        return draws;
    }
};

} // namespace

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_KeepSpecialShotsUntilTheirEffectsResolve", "[battle][projectiles]")
{
    const auto kind = GENERATE(0U, 1U, 2U, 3U, 4U);
    CAPTURE(kind);
    weapon.flags = weapon_flag::specialClass | kind;
    launch(combat::ImpactResult::None, 10);
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    CHECK(battle.shotCount == 1);
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_KeepOnlyTheLastLiftaBeam", "[battle][projectiles]")
{
    weapon.flags = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    launch(combat::ImpactResult::None, 10).data = LiftBeam{.first = true};
    launch(combat::ImpactResult::None, 20).data = LiftBeam{.last = true};
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    REQUIRE(battle.shotCount == 1);
    CHECK(battle.shots.front().isLifting());
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_PreserveAnOverloadingTower", "[battle][projectiles]")
{
    weapon.flags = weapon_flag::effectClass | weapon_flag::weirdboyTower;
    launch(combat::ImpactResult::None, 10).data = TowerOverload{};
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    CHECK(battle.shotCount == 1);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_WaitForTheShotToReachTheDeflector", "[battle][projectiles]")
{
    auto & shot = launch(combat::ImpactResult::Deflected, 10);
    shot.redirected = true;
    advanceProjectiles(*game, 9);
    REQUIRE(game->session.battle->shotCount == 1);
    CHECK(shot.redirected);
    CHECK(shot.flight.remaining == 1);
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_KeepABlastWithoutADirectHit", "[battle][projectiles]")
{
    weapon.flags = weapon_flag::indirectClass;
    launch(combat::ImpactResult::None, 10).area = 1;
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    CHECK(battle.shotCount == 1);
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_LetHarmlessRoundsContinueAsTrails", "[battle][projectiles]")
{
    const auto flags = GENERATE(weapon_flag::indirectClass,
                                weapon_flag::effectClass | weapon_flag::kustomKannon,
                                weapon_flag::specialClass | 5U,
                                weapon_flag::specialClass | 6U);
    CAPTURE(flags);
    weapon.flags = flags;
    launch(combat::ImpactResult::None, 10);
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    REQUIRE(battle.shotCount == 0);
    CHECK(battle.trailCount == 1);
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_ReleaseTheBubbleChukkaAfterItFires", "[battle][projectiles]")
{
    weapon.key = weapon_key::bubbleChukka;
    launch(combat::ImpactResult::None, 10);
    auto & battle = *game->session.battle;
    releaseMisses(battle);
    CHECK(battle.shotCount == 0);
}

TEST_CASE_METHOD(Volley, "ReleaseMisses_Should_StopAddingTrailsAtCapacity", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    const int capacity = static_cast<int>(battle.trails.size());
    battle.trailCount = capacity - 1;
    launch(combat::ImpactResult::None, 10);
    launch(combat::ImpactResult::None, 20);
    releaseMisses(battle);
    REQUIRE(battle.trailCount == capacity);
    CHECK(battle.trails.back().flight.remaining == 10);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_PreserveTheBoundaryBetweenOverlappingVolleys", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    launch(intercepted, 30);
    launch(combat::ImpactResult::None, 10);
    battle.volleyStart = 2;
    launch(penetrated, 20);
    advanceProjectiles(*game, 10);
    REQUIRE(battle.shotCount == 2);
    CHECK(battle.volleyStart == 1);
    CHECK(battle.shots.at(battle.volleyStart).result == penetrated);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ShowEachBlastFrameEvenWhenOneTickSpansSeveral", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    battle.timing.blast.ms.fill(10);
    battle.blastCount = 1;
    battle.blasts.front() = {.x = 35, .y = 48};
    std::vector<int> frames;
    game->events.add(
        [&frames](const Event & event)
        {
            if (const auto * flash = std::get_if<battle_event::BlastSpread>(&event))
            {
                frames.push_back(flash->frame);
            }
        });
    advanceProjectiles(*game, 10);
    REQUIRE(frames == std::vector{0});
    advanceProjectiles(*game, 49);
    CHECK(frames == std::vector{0, 1, 2, 3, 4});
    REQUIRE(battle.blastCount == 1);
    advanceProjectiles(*game, 1);
    CHECK(battle.blastCount == 0);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_PauseForTwoHundredMillisecondsAfterABlast", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    battle.blastCount = 1;
    battle.blasts.front() = {.frame = 4, .remaining = 1};
    advanceProjectiles(*game, 1);
    REQUIRE(battle.activity.is(BattleActivity::Pause));
    CHECK(battle.activity.delay() == 200);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_KeepTheUnitCompletionDelayAfterABlast", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    battle.activity.finishUnit(350);
    battle.blastCount = 1;
    battle.blasts.front() = {.frame = 4, .remaining = 1};
    advanceProjectiles(*game, 1);
    REQUIRE(battle.activity.is(BattleActivity::UnitDone));
    CHECK(battle.activity.delay() == 350);
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_LeaveARepeatBarragePendingAfterABlast", "[battle][projectiles]")
{
    auto & battle = *game->session.battle;
    battle.activity.repeatBarrage();
    battle.blastCount = 1;
    battle.blasts.front() = {.frame = 4, .remaining = 1};
    advanceProjectiles(*game, 1);
    CHECK(battle.activity.is(BattleActivity::Barrage));
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_TrailSmokeBehindOrdinaryShotsOnly", "[battle][projectiles]")
{
    const auto flags = GENERATE(0U, weapon_flag::specialClass | 4U, weapon_flag::effectClass | weapon_flag::liftaDroppa);
    CAPTURE(flags);
    auto & battle = *game->session.battle;
    weapon.flags = flags;
    weapon.secondary = 7;
    battle.timing.missiles.front().key = 7;
    launchAnimated(1, 4);
    battle.shots.front().flight.dx = 60;
    std::vector<int> smoke;
    game->events.add(
        [&smoke](const Event & event)
        {
            if (const auto * trail = std::get_if<battle_event::SmokeTrailed>(&event))
            {
                smoke.push_back(trail->x);
            }
        });
    advanceProjectiles(*game, 21);
    CHECK(smoke == (flags == 0U ? std::vector{0, 20, 40} : std::vector<int>{}));
}

TEST_CASE_METHOD(Volley, "AdvanceProjectiles_Should_ResolveLastWeaponSlotFirst_If_HitsAreSimultaneous", "[battle][projectiles]")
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
    game->random.observe = [](const char * site, uint32_t, uint32_t, int) { trace += std::string{"roll:"} + site + ';'; };
    launch(intercepted, 10);
    advanceProjectiles(*game, 10);
    CHECK(trace == "roll:shield_sound:1;play:shield_sound:1;roll:next_seeded:1;roll:shield_hit:1;");
}
