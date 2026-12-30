#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{

struct Barrage : test_support::TwoUnits
{
    Weapon howitzer{.flags = weapon_flag::indirectClass, .range = 20, .penetration = 80, .rateOfFire = 6};
    uint32_t now{};

    explicit Barrage(uint32_t seed)
    {
        gun.flags = weapon_flag::indirectClass;
        gun.rateOfFire = 4;
        type.count = 2;
        type.weaponsInSlot.at(1) = 1;
        type.baseHitChance.at(1) = 80;
        type.weapon.at(1) = &howitzer;
        type.offsets.at(1) = {24, -20, 0};
        session->zoom = 2;
        session->cursor = 0;
        shooter->target = 1;
        shooter->position.facing = board::standing(4);

        for (const int x : {8, 9, 11, 12})
        {
            add(foe, 1, {.x = x, .y = 14});
        }

        // A zero-length idle pose would never advance.
        timing->idle.fill({.ms = 100});

        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).squadMemberDelays.fill(1);
        }

        game->root = FL_TEST_DIRECTORY;
        // Keep the cursor off the map, which has no artwork to point at.
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        game->random.counter = seed;
        game->screen = Screen::Battle;
        battle->speed = 2;
        game->timers.schedule(battle->activityTimer, battle, 200, 0);
        game->timers.schedule(battle->animation, battle, 10, 0);
    }

    [[nodiscard]] bool fire()
    {
        shooter->shotsRemaining = 1;
        battle->bank = weapon_bank::primary;
        return submit(*game, battle_order::Fire{}).has_value();
    }

    void advance(const std::vector<uint32_t> & frames, uint32_t duration)
    {
        const uint32_t end = now + duration;

        for (size_t i = 0; now < end; i++)
        {
            now += frames.at(i % frames.size());
            pollGame(game.get(), now);
        }
    }

    auto play(const std::vector<uint32_t> & frames)
    {
        std::vector<std::pair<bool, uint64_t>> rounds;

        for (int order = 0; order < 3; order++)
        {
            const bool fired = fire();
            if (order == 0)
            {
                REQUIRE(fired);
            }
            advance(frames, 5000);
            rounds.emplace_back(fired, stateHash(*session, game->random));
        }

        return rounds;
    }
};

} // namespace

TEST_CASE("PollGame_Should_GiveSameResult_If_FramesAreUneven", "[battle][loop]")
{
    const uint32_t seed = GENERATE(range(0U, 20U));
    CHECK(Barrage{seed}.play({10}) == Barrage{seed}.play({7, 240, 19, 180, 31}));
}

TEST_CASE("PollGame_Should_GiveSameResult_If_GameStutters", "[battle][loop]")
{
    const uint32_t seed = GENERATE(range(0U, 20U));
    CHECK(Barrage{seed}.play({10}) == Barrage{seed}.play({10, 10, 1500}));
}

TEST_CASE("PollGame_Should_NotRushBattle_If_StutterIsLong", "[battle][loop]")
{
    const Barrage stutter{1};
    stutter.battle->activity.pause(10000);
    pollGame(stutter.game.get(), 60000);
    CHECK(stutter.battle->activity.delay() > 9000);
}

TEST_CASE("PollGame_Should_GiveSameResult_If_DialogOpensDuringFlight", "[battle][loop]")
{
    const uint32_t seed = GENERATE(range(0U, 20U));
    Barrage steady{seed};
    Barrage interrupted{seed};
    REQUIRE(interrupted.fire());
    interrupted.advance({10}, 20);
    interrupted.game->screen = Screen::EndPhase;
    interrupted.advance({10}, 3000);
    interrupted.game->screen = Screen::Battle;
    interrupted.advance({10}, 5000);
    REQUIRE(steady.fire());
    steady.advance({10}, 5000);
    CHECK(stateHash(*interrupted.session, interrupted.game->random) == stateHash(*steady.session, steady.game->random));
}

TEST_CASE("StateHash_Should_IgnorePoses", "[battle][loop]")
{
    Barrage battle{1};
    const auto before = stateHash(*battle.session, battle.game->random);
    battle.session->viewOf(*battle.shooter).poseFrame.fill(3);
    CHECK(stateHash(*battle.session, battle.game->random) == before);
}

TEST_CASE("StateHash_Should_Change_If_SquadMemberStandsElsewhere", "[battle][loop]")
{
    Barrage battle{1};
    const auto before = stateHash(*battle.session, battle.game->random);
    battle.target->memberOffsets.front().front()++;
    CHECK(stateHash(*battle.session, battle.game->random) != before);
}

TEST_CASE("StateHash_Should_Change_If_UnitIsDamaged", "[battle][loop]")
{
    Barrage battle{1};
    const auto before = stateHash(*battle.session, battle.game->random);
    battle.target->hitsTaken++;
    CHECK(stateHash(*battle.session, battle.game->random) != before);
}

TEST_CASE("PollGame_Should_GiveSameResult_If_CosmeticDrawsAreAdded", "[battle][loop]")
{
    const uint32_t seed = GENERATE(range(0U, 20U));
    Barrage plain{seed};
    Barrage decorated{seed};
    REQUIRE(plain.fire());
    REQUIRE(decorated.fire());

    for (int i = 0; i < 500; i++)
    {
        plain.advance({10}, 10);
        decorated.advance({10}, 10);
        CosmeticRandom{decorated.game->random}.draw("test");
    }

    CHECK(stateHash(*decorated.session, decorated.game->random) == stateHash(*plain.session, plain.game->random));
}
