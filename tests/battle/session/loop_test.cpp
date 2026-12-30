#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "fl/surface.hpp"
#include "fl/ui/battle_view.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

namespace
{

struct Clock : test_support::TwoUnits
{
    BattleView * view = session->battleView.get();

    Clock()
    {
        game->screen = Screen::Battle;
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        session->zoom = 2;
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
    }

    void scheduleActivity()
    {
        session->currentPlayer = 1;
        game->timers.schedule(battle->activityTimer, battle, 20, 0);
    }
};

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

TEST_CASE_METHOD(Clock, "PollOnce_Should_RefreshTheHoverOnlyAfterThirtyTwoMilliseconds", "[battle][loop]")
{
    const auto elapsed = GENERATE(31U, 32U, 33U);
    CAPTURE(elapsed);
    view->combat_hover = true;
    view->repaint = true;
    CHECK(pollOnce(game.get(), elapsed) == (elapsed > 32));
    CHECK(view->combat_hover == (elapsed <= 32));
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_ShowTheBusyCursorWhileTheShotIsInFlight", "[battle][loop]")
{
    battle->activity.awaitImpact();
    view->combat_hover = true;
    REQUIRE(pollOnce(game.get(), 33));
    CHECK(session->cursor == 9);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_DeferPickingUntilTheFirstPaint", "[battle][loop]")
{
    const bool combat = GENERATE(false, true);
    CAPTURE(combat);
    view->combat_hover = combat;
    view->repaint = false;
    view->rejectedOrderHint = !combat;
    view->skipHover = true;
    REQUIRE(pollOnce(game.get(), 33));
    CHECK(view->await_hover);
    CHECK_FALSE(view->skipHover);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_ServiceOnlyOneReadyTimerAtATime", "[battle][loop]")
{
    game->timers.schedule(battle->music, battle, 1000, 0);
    game->timers.schedule(battle->activityTimer, battle, 200, 0);
    REQUIRE(pollOnce(game.get(), 1000));
    CHECK((battle->music.start() == 1000) != (battle->activityTimer.start() == 1000));
    REQUIRE(pollOnce(game.get(), 1000));
    CHECK(battle->music.start() == 1000);
    CHECK(battle->activityTimer.start() == 1000);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_RoundThePlaylistClockToTheNearestSecond", "[battle][loop]")
{
    const auto elapsed = GENERATE(499U, 500U, 501U);
    CAPTURE(elapsed);
    view->music_delay = 2;
    game->timers.schedule(battle->music, battle, 100, 0);
    REQUIRE(pollOnce(game.get(), elapsed));
    CHECK(view->music_delay == (elapsed < 500 ? 2 : 1));
}

TEST_CASE_METHOD(Clock, "PollGame_Should_LeaveTheBattleClockRunningUnderThePicker", "[battle][loop]")
{
    game->screen = Screen::EndPhase;
    game->picker.owners.allocate(1);
    REQUIRE(game->picker.owners);
    game->timers.schedule(battle->music, battle, 1000, 0);
    view->music_delay = 2;
    pollGame(game.get(), 1000);
    CHECK(view->music_delay == 1);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_LeaveDeploymentPosesAloneDuringBattle", "[battle][loop]")
{
    session->painted = false;
    game->timers.schedule(session->deploy_timer, session, 10, 0);
    REQUIRE(pollOnce(game.get(), 10));
    CHECK_FALSE(session->painted);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_ServiceTheCornerMapWithoutAdvancingDeployment", "[battle][loop]")
{
    const auto screen = GENERATE(Screen::Deploy, Screen::QuickBattle, Screen::CompanyScreen);
    CAPTURE(screen);
    game->screen = screen;
    session->painted = false;
    game->timers.schedule(session->corner_map_timer, session, 10, 0);
    REQUIRE(pollOnce(game.get(), 10));
    CHECK_FALSE(session->painted);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_LeaveDeploymentTimersPendingOnTheStrategicMap", "[battle][loop]")
{
    game->screen = Screen::StrategicMap;
    game->timers.schedule(session->deploy_timer, session, 10, 0);
    CHECK_FALSE(pollOnce(game.get(), 33));
    CHECK(session->deploy_timer.start() == 0);
    CHECK(game->hover_tick == 33);
}

TEST_CASE_METHOD(Clock, "PollGame_Should_RefreshHoverWithoutAScheduledAnimation", "[battle][loop]")
{
    pollGame(game.get(), 33);
    CHECK(game->hover_tick == 33);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_StopAtAComputerHandoverDuringReview", "[battle][loop]")
{
    scheduleActivity();
    session->review = 1;
    battle->activity.handOver();
    REQUIRE(pollOnce(game.get(), 33));
    CHECK(battle->activity.idle());
    CHECK(game->hover_tick == 0);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_DelayTheComputerOrder_If_ALateShotDestroysTheSelectedUnit", "[battle][loop]")
{
    scheduleActivity();
    game->timers.schedule(battle->animation, battle, 20, 0);
    session->selected = 1;
    timing->idle.fill({.ms = 100});
    battle->shotCount = 1;
    Projectile & shot = battle->shots.front();
    shot = {.weapon = &gun, .target = 1, .tile = target->position, .flight = {.remaining = 1, .sheet = -1}};
    shot.land(combat::ImpactResult::Penetrated);
    pollOnce(game.get(), 33);
    REQUIRE(target->isDestroyed());
    CHECK(session->currentPlayer == 1);
    CHECK(battle->activity.is(BattleActivity::UnitDone));
    CHECK(battle->activity.delay() == 500);
}

TEST_CASE_METHOD(Clock, "PollOnce_Should_OpenTheDefeatPromptAfterTheComputerEndsThePhase", "[battle][loop]")
{
    const bool nested = GENERATE(false, true);
    CAPTURE(nested);
    scheduleActivity();
    session->armies.front().moraleScore = 0;
    if (nested)
    {
        game->searchStep = [](BattleGame &) {};
    }
    game->events.add(
        [this](const Event & event)
        {
            if (std::holds_alternative<battle_event::BattleDecided>(event))
            {
                battle->awaitingAnswer = true;
            }
        });
    REQUIRE(pollOnce(game.get(), 33));
    CHECK(game->screen == Screen::Vanquished);
    CHECK(game->hover_tick == 33);
}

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
