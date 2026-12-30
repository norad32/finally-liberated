#include "fl/battle/army.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/playback.hpp"
#include "fl/battle/timing.hpp"
#include "fl/core/input.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/surface.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>

namespace
{

// Two units on each side, against the computer.
struct ReplayBattle : test_support::TwoUnits
{
    DetachmentCard card{.cost = 100, .count = 2, .unitTypes = {&foe, &foe}};
    DetachmentCard own{.cost = 100, .count = 2, .unitTypes = {&type, &type}};

    int rejected{};

    explicit ReplayBattle(uint32_t seed = 7)
    {
        constexpr size_t tiles = size_t{size} * size;
        std::ranges::fill(session->map.tiles.view(), Tile{.terrain = board::difficultTerrain});
        session->search.routeCosts.allocate(tiles);
        session->search.influence.allocate(tiles);
        session->flags = session_flag::quickBattle;
        session->armies.front().human = true;
        session->armies.at(1).human = false;
        session->armies.front().cards.front() = &own;
        session->armies.at(1).cards.front() = &card;
        session->turn = 1;
        type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
        foe.flags = unit_type_flag::vehicle;
        foe.count = 1;
        foe.weaponsInSlot.front() = 1;
        foe.baseHitChance.front() = 80;
        foe.weapon.front() = &gun;
        type.hits = foe.hits = 20;
        type.halfMovementRate = foe.halfMovementRate = 4;
        shooter->movementPoints = 4;
        shooter->position.facing = board::standing(0);
        Unit & second = add(type, 0, {.x = 6, .y = 6, .facing = board::standing(2)});
        second.shotsRemaining = 1;
        second.movementPoints = 4;
        add(foe, 1, {.x = 14, .y = 18});

        for (int i = 0; i < session->count; i++)
        {
            session->units.at(i).flags |= unit_flag::multipleHits;
        }

        timing->idle.fill({.ms = 100});
        timing->drive.front().fill({.steps = {{{.ms = 10, .dy = 1}}}, .count = 1});
        battle->timing.missiles.front().key = 5;
        gun.primary = 5;
        battle->timing.missiles.front().flight.fill({.ms = {10}, .count = 1});
        battle->timing.blast = {.ms = {40}, .count = 1};
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 2000;
        battle->lastUnitIndex = -1;
        session->zoom = 2; // The whole map fits, so the view never pans.
        game->x = canvas::width - 1;
        game->y = canvas::height - 1;
        game->root = FL_TEST_DIRECTORY;
        game->random.counter = seed;
        game->screen = Screen::Battle;
        battle->speed = 2;
        game->timers.schedule(battle->activityTimer, battle, 200, 0);
        game->timers.schedule(battle->animation, battle, 10, 0);
        strcpy(session->battleView->turnAnnouncementFormat.data(), "%s: %d");
    }

    void run(uint32_t steps)
    {
        for (uint32_t i = 0; (i < steps) && session->battle; i++)
        {
            pollGame(game.get(), battle->animation.start() + 10);
        }
    }

    // Some of the orders are rejected.
    void order(const BattleOrder & issuedOrder)
    {
        if (!submit(*game, issuedOrder))
        {
            rejected++;
        }
    }

    // Plays a few turns with simple orders.
    void play()
    {
        for (int i = 0; i < 120; i++)
        {
            run(37);

            if (game->screen != Screen::Battle)
            {
                order(battle_order::StartPhase{});
            }
            else if (session->currentPlayer == 0)
            {
                giveOrder(i);
            }
        }
    }

    void giveOrder(int number)
    {
        const int unitIndex = session->selected;
        const Position at = session->units.at(unitIndex).position;

        switch (number % 5)
        {
            case 0:
                order(battle_order::Move{.unitIndex = unitIndex, .goal = {.x = at.x, .y = at.y + 1}});
                break;
            case 1:
                order(battle_order::CycleTarget{.unitIndex = unitIndex});
                break;
            case 2:
                order(battle_order::Fire{.unitIndex = unitIndex});
                break;
            case 3:
                order(battle_order::CycleUnit{});
                break;
            default:
                order(battle_order::EndPhase{});
                break;
        }
    }
};

} // namespace

TEST_CASE("PlayBack_Should_LeadToTheSameStates", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle original;
    original.game->orderLog = &log;
    original.play();
    REQUIRE(log.size() > 10);
    CHECK(original.session->turn > 1);
    CHECK(original.game->random.counter > 7);

    ReplayBattle copy;
    CHECK(playBack(*copy.game, log) == std::nullopt);
}

TEST_CASE("PlayBack_Should_RepeatChangesOfTheInterface", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle original;
    original.game->orderLog = &log;

    for (int i = 0; i < 40; i++)
    {
        original.run(23);

        if (original.game->screen != Screen::Battle)
        {
            handoverAndDeploymentInput(original.game.get(), {.type = EventType::Key, .key = key_code::enter});
        }
        else if (original.session->currentPlayer == 0)
        {
            showRange(*original.game);
            original.order(battle_order::SelectBank{.bank = i % 2});
            original.order(battle_order::SetFormation{.together = i % 3 == 0});
            original.game->random.state++; // As if a voice had been chosen.
            original.giveOrder(i);
        }
    }

    REQUIRE(log.size() > 10);
    ReplayBattle copy;
    CHECK(playBack(*copy.game, log) == std::nullopt);
}

TEST_CASE("PlayBack_Should_ReportFirstDifference_If_DiceDiffer", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle original;
    original.game->orderLog = &log;
    original.play();

    ReplayBattle copy{8};
    CHECK(playBack(*copy.game, log) == 0);
}

TEST_CASE("PlayBack_Should_StopBeforeTheFirstOrderThatNeedsAPausedClock", "[battle][replay]")
{
    ReplayBattle replay;
    replay.game->screen = Screen::EndPhase;
    const OrderLog log{{.step = replay.battle->step + 1, .order = battle_order::SetFormation{.together = true}}};
    REQUIRE_FALSE(replay.session->moveInFormation);
    CHECK(playBack(*replay.game, log) == 0);
    CHECK_FALSE(replay.session->moveInFormation);
}

TEST_CASE("PlayBack_Should_ReportTheFirstOrderAfterTheBattleHasEnded", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle original;
    original.game->orderLog = &log;
    original.order(battle_order::SetFormation{.together = true});
    REQUIRE(log.size() == 1);
    auto finished = std::make_unique<Game>();
    REQUIRE_FALSE(finished->session.battle);
    CHECK(playBack(*finished, log) == 0);
    CHECK_FALSE(finished->session.moveInFormation);
}

TEST_CASE("PlayBack_Should_StopAdvancingTheClockWhenReviewEnds", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle original;
    original.game->orderLog = &log;
    original.run(3);
    original.order(battle_order::SetFormation{.together = true});
    REQUIRE(log.size() == 1);
    REQUIRE(log.front().step > 1);
    test_support::TwoUnits replay;
    replay.game->root = FL_TEST_DIRECTORY;
    replay.game->screen = Screen::Battle;
    replay.game->timers.schedule(replay.battle->animation, replay.battle, 10, 0);
    replay.session->armyCount = 2;
    replay.session->currentPlayer = replay.session->viewer = 1;
    replay.session->review = 1;
    replay.session->selected = 1;
    replay.target->detached = true;
    replay.target->flags |= unit_flag::destroyed;
    replay.battle->activity.finishUnit(1);
    CHECK(playBack(*replay.game, log) == 0);
    CHECK_FALSE(replay.session->battle);
}

TEST_CASE("OrderLog_Should_LeaveOutOrdersOfTheComputer", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle replayBattle;
    replayBattle.game->orderLog = &log;
    REQUIRE(submit(*replayBattle.game, battle_order::EndPhase{}));
    REQUIRE(replayBattle.session->currentPlayer == 1);
    replayBattle.run(20);
    REQUIRE(submit(*replayBattle.game, battle_order::StartPhase{}));
    replayBattle.run(200);
    CHECK(replayBattle.game->random.counter > 7);
    CHECK(log.size() == 2);
}

TEST_CASE("OrderLog_Should_LeaveOutRejectedOrders", "[battle][replay]")
{
    OrderLog log;
    ReplayBattle replayBattle;
    replayBattle.game->orderLog = &log;
    CHECK_FALSE(submit(*replayBattle.game, battle_order::MarkUnitDone{.unitIndex = 1}));
    CHECK(log.empty());
}
