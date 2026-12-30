#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <memory>
#include <variant>
#include <vector>

namespace
{

struct Simulation
{
    std::unique_ptr<Battlefield> field = std::make_unique<Battlefield>();
    BattleGame game{.battlefield = *field};
    StepView view;
    Weapon gun{.range = 20, .penetration = 50, .rateOfFire = 1};
    UnitType tank{
        .flags = unit_type_flag::vehicle,
        .halfMovementRate = 4,
        .weaponsInSlot = {1},
        .count = 1,
        .weapon = {&gun},
    };
    UnitTiming timing{};
    Unit * mover = &field->units.front();
    std::vector<Event> events;

    Simulation()
    {
        field->battle = std::make_unique<Battle>();
        field->flags = session_flag::quickBattle;
        field->map.width = field->map.height = 24;
        field->map.tiles.allocate(576);
        field->search.routeCosts.allocate(576);
        REQUIRE(field->map.tiles);
        REQUIRE(field->search.routeCosts);
        field->count = 2;
        for (int i = 0; i < 2; i++)
        {
            Unit & unit = field->units.at(i);
            unit.position = {.x = 10, .y = 10 + (4 * i), .facing = board::standing(4)};
            unit.armyIndex = i;
            unit.unitType = &tank;
            unit.timing = &timing;
            unit.movementPoints = 8;
            unit.shotsRemaining = 1;
            field->armies.at(i).moraleScore = 100;
        }
        timing.drive.front().fill({.steps = {{{.ms = 100, .dy = 1}}}, .count = 1});
        game.events.add([this](const Event & event) { events.push_back(event); });
    }

    void tick(int ms) { REQUIRE(stepBattle(game, ms, view)); }

    void advance(int ticks)
    {
        for (int i = 0; i < ticks; i++)
        {
            REQUIRE(advanceBattle(game));
        }
    }

    Projectile & inFlight()
    {
        field->battle->shotCount = 1;
        auto & shot = field->battle->shots.front();
        shot = {.weapon = &gun, .target = 1, .tile = {.x = 10, .y = 14}, .flight = {.remaining = 500, .sheet = -1}};
        return shot;
    }

    void review()
    {
        field->review = 1;
        field->currentPlayer = 1;
        game.events.add(
            [this](const Event & event)
            {
                if (std::holds_alternative<battle_event::ReviewEnded>(event))
                {
                    field->battle.reset();
                }
            });
    }
};

} // namespace

TEST_CASE_METHOD(Simulation, "AdvanceBattle_Should_LeaveTheClockAloneWithoutABattle", "[battle][simulation]")
{
    field->battle.reset();
    CHECK_FALSE(advanceBattle(game));
    CHECK(game.now == 0);
}

TEST_CASE_METHOD(Simulation, "AdvanceBattle_Should_ScaleAnimationTimeButNotTheClock", "[battle][simulation]")
{
    const int speed = GENERATE(1, 2, 3, 4, 5);
    CAPTURE(speed);
    REQUIRE(submit(game, battle_order::SetSpeed{.speed = speed}));
    field->battle->activity.pause(100);
    REQUIRE(advanceBattle(game));
    CHECK(game.now == 10);
    CHECK(field->battle->activity.delay() == 95 - (5 * speed));
}

TEST_CASE_METHOD(Simulation, "AdvanceBattle_Should_HandOverOnTheTwentiethTick", "[battle][simulation]")
{
    field->currentPlayer = 1;
    field->armies.at(1).human = true;
    field->battle->activity.handOver();
    advance(19);
    REQUIRE(field->viewer == 0);
    advance(1);
    CHECK(field->viewer == 1);
    CHECK(field->selected == 1);
    CHECK(field->battle->activity.idle());
}

TEST_CASE_METHOD(Simulation, "AdvanceBattle_Should_Stop_If_TheComputerClosesTheReview", "[battle][simulation]")
{
    review();
    field->battle->step = 19;
    CHECK_FALSE(advanceBattle(game));
    CHECK_FALSE(field->battle);
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_Stop_If_TheLastReviewingUnitIsLost", "[battle][simulation]")
{
    review();
    field->viewer = 1;
    field->armies.at(1).human = true;
    field->selected = 1;
    Unit & lost = field->units.at(1);
    lost.flags |= unit_flag::destroyed;
    lost.detached = true;
    field->battle->activity.finishUnit(10);
    CHECK_FALSE(stepBattle(game, 10, view));
    CHECK_FALSE(field->battle);
}

TEST_CASE_METHOD(Simulation, "DispatchActivity_Should_OnlyAnnounceHumanHandoversInReview", "[battle][simulation]")
{
    const bool human = GENERATE(false, true);
    CAPTURE(human);
    field->review = 1;
    field->currentPlayer = 1;
    field->armies.at(1).human = human;
    field->battle->activity.handOver();
    CHECK(dispatchActivity(game) == (human ? BattleActivityResult::Handover : BattleActivityResult::Stop));
    CHECK(field->battle->activity.idle() == !human);
}

TEST_CASE_METHOD(Simulation, "DispatchActivity_Should_NotForceAHandoverDuringReview", "[battle][simulation]")
{
    field->currentPlayer = 1;
    field->armies.at(1).human = true;
    field->review = 1;
    CHECK(dispatchActivity(game) == BattleActivityResult::Continue);
    CHECK(field->battle->activity.idle());
}

TEST_CASE_METHOD(Simulation, "GiveAiOrder_Should_WaitForThePlayerToAcknowledgeDefeat", "[battle][simulation]")
{
    field->currentPlayer = 1;
    field->armies.front().moraleScore = 0;
    game.events.add(
        [this](const Event & event)
        {
            if (std::holds_alternative<battle_event::BattleDecided>(event))
            {
                field->battle->awaitingAnswer = true;
            }
        });
    CHECK(giveAiOrder(game) == BattleActivityResult::Vanquished);
    CHECK(field->review == 1);
}

TEST_CASE_METHOD(Simulation, "DispatchActivity_Should_FireAtTheRequestedTileAfterTurning", "[battle][simulation]")
{
    gun.flags = weapon_flag::indirectClass;
    mover->position.facing = board::standing(3);
    const Position tile{.x = 10, .y = 16};
    REQUIRE(submit(game, battle_order::FireAtLocation{.tile = tile}));
    REQUIRE(field->battle->activity.is(BattleActivity::RotatingToFire));
    REQUIRE(mover->shotsRemaining == 1);
    REQUIRE(dispatchActivity(game) == BattleActivityResult::Continue);
    REQUIRE(field->battle->shotCount == 1);
    CHECK(sameTile(field->battle->shots.front().tile, tile));
    CHECK(mover->shotsRemaining == 0);
}

TEST_CASE("RotateToFire_Should_EncodeTheSelectedWeaponBankInTheSavedActivity", "[battle][simulation]")
{
    struct Rotation
    {
        int bank;
        int code;
    };
    const auto rotation = GENERATE(Rotation{0, 0x0f}, Rotation{1, 0xf0}, Rotation{2, 0xf00}, Rotation{3, 0xf000});
    CAPTURE(rotation.bank);
    BattleActivityState activity;
    activity.rotateToFire(rotation.bank);
    REQUIRE(activity.current() == BattleActivity::RotatingToFire);
    CHECK(activity.code() == rotation.code);
    CHECK(activity.rotatingWith(rotation.bank));
    CHECK_FALSE(activity.rotatingWith((rotation.bank + 1) % 4));
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_FocusOnTheImpactTileForTenSeconds", "[battle][simulation]")
{
    const int elapsed = GENERATE(9, 10, 11);
    CAPTURE(elapsed);
    const Position tile{.x = 6, .y = 12};
    field->battle->areaFocus = tile;
    field->battle->activity.followToTile(10);
    tick(elapsed);
    CHECK(std::ranges::count(events, Event{battle_event::ImpactAwaited{.tile = tile}}) == (elapsed < 10 ? 0 : 1));
    CHECK(field->battle->activity.delay() == (elapsed < 10 ? 1 : 10000));
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_WaitForAnAreaHitWithoutAnIndividualTarget", "[battle][simulation]")
{
    auto & shot = inFlight();
    shot.target = -1;
    shot.area = 1;
    gun.flags = weapon_flag::indirectClass;
    field->battle->activity.followShot(10);
    tick(10);
    CHECK(field->battle->activity.is(BattleActivity::AwaitingImpact));
    CHECK(events.empty());
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_WaitForTheLastLiftaDroppaBeam", "[battle][simulation]")
{
    const bool last = GENERATE(false, true);
    CAPTURE(last);
    gun.flags = weapon_flag::effectClass | weapon_flag::liftaDroppa;
    inFlight().data = LiftBeam{.last = last};
    field->battle->activity.followShot(10);
    tick(10);
    CHECK(field->battle->activity.is(BattleActivity::AwaitingImpact) == last);
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_ReleaseTheCamera_If_TheVolleyHasAlreadyLanded", "[battle][simulation]")
{
    field->battle->activity.followShot(10);
    tick(10);
    CHECK(field->battle->activity.idle());
    CHECK(events.empty());
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_PauseAfterTheLastOutstandingImpact", "[battle][simulation]")
{
    field->battle->activity.awaitImpact();
    tick(10);
    REQUIRE(field->battle->activity.is(BattleActivity::Pause));
    CHECK(field->battle->activity.delay() == 750);
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_ReleaseForgottenShotsWithoutWaitingForImpact", "[battle][simulation]")
{
    const bool following = GENERATE(false, true);
    CAPTURE(following);
    inFlight().land(combat::ImpactResult::Stopped);
    field->battle->impactForgotten = true;
    if (following)
    {
        field->battle->activity.followShot(10);
    }
    else
    {
        field->battle->activity.awaitImpact();
    }
    tick(10);
    REQUIRE(field->battle->shotCount == 1);
    CHECK(field->battle->activity.is(following ? BattleActivity::Idle : BattleActivity::Pause));
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_KeepOnlyWalkingUnitsMoving_If_ContactEnds", "[battle][simulation]")
{
    const bool turning = GENERATE(false, true);
    CAPTURE(turning);
    mover->position.facing = board::standing(turning ? 2 : 4);
    field->battle->activity.wait(1);
    REQUIRE(submit(game, battle_order::Move{.goal = {.x = 10, .y = 12}}));
    REQUIRE(field->battle->activity.is(BattleActivity::Moving));
    tick(0);
    REQUIRE(field->battle->activity.delay() == 1);
    tick(1);
    CHECK(std::ranges::count(events, Event{battle_event::MoveInterrupted{.walking = !turning}}) == 1);
    CHECK(field->battle->activity.idle());
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_ClearTheSelectionAfterComputerMovement", "[battle][simulation]")
{
    field->currentPlayer = 1;
    field->selected = 1;
    field->battle->activity.move();
    field->battle->activity.wait(1);
    tick(1);
    CHECK(field->battle->noSelection);
    CHECK(events.empty());
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_KeepTheSelectionAfterSnapFireAgainstASurvivor", "[battle][simulation]")
{
    const bool selected = GENERATE(false, true);
    CAPTURE(selected);
    field->battle->reacting = true;
    field->battle->noSelection = !selected;
    field->battle->activity.pause(10);
    tick(10);
    CHECK_FALSE(field->battle->reacting);
    CHECK(field->battle->noSelection == !selected);
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_RemoveAnExpiredMovingBarrage", "[battle][simulation]")
{
    field->battle->movingBarrageCount = 1;
    auto & barrage = field->battle->movingBarrages.front();
    barrage.weapon = &gun;
    barrage.stage = MovingBarrageStage::Expiring;
    barrage.delay = 10;
    tick(9);
    REQUIRE(field->battle->movingBarrageCount == 1);
    tick(1);
    CHECK(field->battle->movingBarrageCount == 0);
}

TEST_CASE_METHOD(Simulation, "StepBattle_Should_ReleaseAPushedUnitLostAfterTheBarrage", "[battle][simulation]")
{
    field->battle->pushCount = 1;
    field->battle->pushes.front().weapon = &gun;
    mover->detached = true;
    tick(10);
    CHECK(field->battle->pushCount == 0);
}
