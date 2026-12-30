#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_game.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <span>
#include <variant>

namespace
{

constexpr unsigned done = 0x80U;

// The human's army faces two computer-controlled Ork armies. Each has one unit.
struct ThreeArmies : test_support::TwoUnits
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&foe}};
    Unit * third = &add(foe, 2, {.x = 14, .y = 14});

    ThreeArmies()
    {
        session->flags = session_flag::quickBattle;
        session->armyCount = 3;
        session->turn = 1;
        session->armies.at(2).armyType = army_type::ork;

        for (Army & army : std::span{session->armies}.first(3))
        {
            army.moraleScore = 100;
            army.cards.front() = &card;
        }
    }

    // Place an objective next to a unit.
    void contest(const Unit & unit) const
    {
        Region & region = session->quickBattleRegion;
        region.objectives.front() = {static_cast<uint32_t>(unit.position.x), static_cast<uint32_t>(unit.position.y)};
        region.objectiveCount = 1;
        session->objectiveOwner.front() = -1;
    }

    [[nodiscard]] int moraleScore(int armyIndex) const { return session->armies.at(armyIndex).moraleScore; }
};

} // namespace

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_PassPhaseToNextArmy", "[battle][phase]")
{
    passPhase(*game);
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_SkipArmyWithoutUnits", "[battle][phase]")
{
    target->flags |= unit_flag::destroyed;
    passPhase(*game);
    CHECK(session->currentPlayer == 2);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_StartNextTurn_If_LastArmyIsDone", "[battle][phase]")
{
    session->currentPlayer = 2;
    passPhase(*game);
    CHECK(session->currentPlayer == 0);
    CHECK(session->turn == 2);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ChargeOnlyIncomingArmy_If_EnemyHoldsObjective", "[battle][phase]")
{
    contest(*shooter);
    target->position = {.x = 10, .y = 20};
    third->position = {.x = 20, .y = 20};
    passPhase(*game);
    CHECK(moraleScore(1) == 75);
    CHECK(moraleScore(2) == 100);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_SkipArmyWithoutOrders_If_InDetachmentMode", "[battle][phase]")
{
    game->playMode = 1;
    session->armies.at(1).detachmentFlags.front() = done;
    passPhase(*game);
    CHECK(session->currentPlayer == 2);
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ChargeEveryAlly_If_TurnEndsInDetachmentMode", "[battle][phase]")
{
    game->playMode = 1;
    contest(*shooter);
    target->position = {.x = 10, .y = 20};
    third->position = {.x = 20, .y = 20};
    session->armies.at(1).detachmentFlags.front() = session->armies.at(2).detachmentFlags.front() = done;
    passPhase(*game);
    CHECK(session->turn == 2);
    CHECK(moraleScore(1) == 75);
    CHECK(moraleScore(2) == 75);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_KeepObjective_If_TwoAlliesAreEquallyClose", "[battle][phase]")
{
    contest(*target);
    shooter->position = {.x = 2, .y = 2};
    third->position = target->position;
    session->currentPlayer = 2;
    passPhase(*game);
    CHECK(moraleScore(0) == 75);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_NeutraliseAnObjective_If_OpponentsTie", "[battle][phase]")
{
    contest(*shooter);
    session->objectiveOwner.front() = 0;
    shooter->position.y = 6;
    passPhase(*game);
    CHECK(session->objectiveOwner.front() == -1);
    CHECK(moraleScore(1) == 100);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_KeepTheLastOwnerBeyondFiveTiles", "[battle][phase]")
{
    contest(*shooter);
    const int distance = GENERATE(4, 5, 6);
    CAPTURE(distance);
    session->objectiveOwner.front() = 1;
    shooter->position.y -= distance;
    target->position.y = 18;
    passPhase(*game);
    CHECK(moraleScore(1) == (distance <= 5 ? 75 : 100));
    CHECK(session->objectiveOwner.front() == (distance <= 5 ? 0 : 1));
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_KeepScoringAnAbandonedObjective", "[battle][phase]")
{
    contest(*shooter);
    session->objectiveOwner.front() = 0;
    shooter->position.y = 3;
    target->position.y = 18;
    recordEvents();
    passPhase(*game);
    CHECK(moraleScore(1) == 75);
    CHECK(std::ranges::count(events, Event{battle_event::ObjectiveTaken{.objective = 0}}) == 0);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_SkipEmbarkedOrDestroyedUnitsWhileTakingObjectives", "[battle][phase]")
{
    const auto flag = GENERATE(unit_flag::destroyed, unit_flag::embarked);
    CAPTURE(flag);
    contest(*shooter);
    shooter->flags |= flag;
    add(type, 0, {.x = 2, .y = 2});
    passPhase(*game);
    CHECK(session->objectiveOwner.front() == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_NeverChargeMoreThanTheRemainingMorale", "[battle][phase]")
{
    const int morale = GENERATE(24, 25, 26);
    CAPTURE(morale);
    contest(*shooter);
    session->armies.at(1).moraleScore = morale;
    passPhase(*game);
    CHECK(moraleScore(1) == (morale == 26 ? 1 : 0));
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ReserveAtMostOneShotPerReusableWeaponBankForSnapFire", "[battle][phase]")
{
    struct Allowance
    {
        int left;
        int reserved;
    };
    const auto shots = GENERATE(Allowance{0, 0}, Allowance{0x100, 0}, Allowance{0x1111, 0x1011}, Allowance{0x2122, 0x1011});
    CAPTURE(shots.left);
    shooter->shotsRemaining = shots.left;
    passPhase(*game);
    CHECK(shooter->snapFireShots == shots.reserved);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ReserveShotsOnlyForTheActivatedDetachment", "[battle][phase]")
{
    game->playMode = 1;
    session->detachmentActivated = 1;
    session->armies.front().cards.at(1) = &card;
    Unit & other = add(type, 0, {.x = 6, .y = 10});
    other.detachment = 1;
    other.shotsRemaining = 2;
    passPhase(*game);
    REQUIRE(shooter->snapFireShots == 1);
    CHECK(other.snapFireShots == 0);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_RefreshIncomingArmy", "[battle][phase]")
{
    foe.halfMovementRate = 4;
    target->entrenching = true;
    passPhase(*game);
    CHECK(target->movementPoints == 8);
    CHECK(third->movementPoints == 0);
    CHECK(target->entrenched);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_FinishDetachmentsOfOutgoingArmy", "[battle][phase]")
{
    shooter->undo.valid = true;
    passPhase(*game);
    CHECK((session->armies.front().detachmentFlags.front() & done) != 0U);
    CHECK_FALSE(shooter->undo.valid);
}

TEST_CASE_METHOD(ThreeArmies, "ClearDefeatedArmy_Should_ClearMoraleScore_If_ArmyHasNoUnits", "[battle][phase]")
{
    clearDefeatedArmy(*session, 1);
    CHECK(session->armies.at(1).moraleScore == 100);
    target->flags |= unit_flag::destroyed;
    clearDefeatedArmy(*session, 1);
    CHECK(session->armies.at(1).moraleScore == 0);
    CHECK(moraleScore(1) == 0);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndPhase_Should_EndPhase_If_DetachmentHasActed", "[battle][phase]")
{
    session->detachmentActivated = 1;
    requestEndPhase(game.get());
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndPhase_Should_BeIgnored_If_ActionIsRunning", "[battle][phase]")
{
    session->detachmentActivated = 1;
    battle->activity.move();
    requestEndPhase(game.get());
    CHECK(session->currentPlayer == 0);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndPhase_Should_BeIgnored_If_ComputerMoves", "[battle][phase]")
{
    session->detachmentActivated = 1;
    session->currentPlayer = 1;
    requestEndPhase(game.get());
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_StartReview_If_OneSideIsLeft", "[battle][phase]")
{
    // In Detachment mode, every phase may end the battle.
    game->playMode = 1;
    target->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    passPhase(*game);
    CHECK(session->review == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ContinueBattle_If_TwoSidesAreLeft", "[battle][phase]")
{
    game->playMode = 1;
    third->flags |= unit_flag::destroyed;
    passPhase(*game);
    CHECK(session->review == 0);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ContinueWithTheSameArmy_If_OpponentsRunOutOfOrders", "[battle][phase]")
{
    const int player = GENERATE(0, 1);
    CAPTURE(player);
    game->playMode = 1;
    session->currentPlayer = session->selected = player;
    session->detachmentActivated = 1;
    for (auto & army : session->armies)
    {
        army.detachmentFlags.front() = done;
    }
    session->armies.at(player).cards.at(1) = &card;
    Unit & next = add(type, player, {.x = 6, .y = 10});
    next.detachment = 1;
    next.shotsRemaining = 1;
    passPhase(*game);
    REQUIRE(session->currentPlayer == player);
    CHECK(session->turn == 1);
    CHECK(battle->noSelection == (player != 0));
    if (player == 0)
    {
        CHECK(session->selected == session->unitIndex(next));
    }
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_CyclePastTheFirstAvailableUnitAfterAutosave", "[battle][phase]")
{
    game->playMode = 1;
    session->detachmentActivated = 1;
    session->armies.at(1).detachmentFlags.front() = session->armies.at(2).detachmentFlags.front() = done;
    session->armies.front().cards.at(1) = &card;
    for (const int x : {6, 8})
    {
        Unit & next = add(type, 0, {.x = x, .y = 10});
        next.detachment = 1;
        next.shotsRemaining = 1;
    }
    int saved = -1;
    game->events.add(
        [&](const Event & event)
        {
            if (std::holds_alternative<battle_event::AutosaveDue>(event))
            {
                saved = session->selected;
            }
        });
    endPlayerPhase(*game);
    REQUIRE(saved == 3);
    CHECK(session->selected == 4);
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_HandOverToTheNextDetachment", "[battle][phase]")
{
    game->playMode = 1;
    session->detachmentActivated = 1;
    endPlayerPhase(*game);
    CHECK(session->currentPlayer == 1);
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_SelectTheViewersUnitAfterTheComputerHandsOver", "[battle][phase]")
{
    game->playMode = 1;
    session->currentPlayer = 2;
    session->selected = 2;
    session->detachmentActivated = 1;
    endPlayerPhase(*game);
    REQUIRE(session->currentPlayer == 0);
    REQUIRE(battle->activity.is(BattleActivity::Handover));
    CHECK(session->selected == 0);
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_CloseReviewBeforeOfferingAnotherActivation", "[battle][phase]")
{
    BattleGame review{.battlefield = *session, .playMode = 1};
    session->review = 1;
    review.events.add([this](const Event & event) { events.push_back(event); });
    endPlayerPhase(review);
    CHECK(session->review == 2);
    CHECK(std::ranges::count(events, Event{battle_event::ReviewEnded{}}) == 1);
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_SkipAnArmyWithOnlyDetachedUnits", "[battle][phase]")
{
    game->playMode = 1;
    target->detached = true;
    passPhase(*game);
    CHECK(session->currentPlayer == 2);
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_WaitForRoutedUnitsBeforeChangingSelection", "[battle][phase]")
{
    game->playMode = 1;
    session->armies.at(1).detachmentFlags.front() = session->armies.at(2).detachmentFlags.front() = done;
    session->armies.at(1).cards.front() = nullptr;
    target->flags |= unit_flag::routed;
    endPlayerPhase(*game);
    REQUIRE(session->currentPlayer == 0);
    CHECK(battle->activity.is(BattleActivity::MovingRoutedUnits));
    CHECK(battle->noSelection);
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_WaitForMovingBarragesBeforeChangingSelection", "[battle][phase]")
{
    const bool barrage = GENERATE(false, true);
    CAPTURE(barrage);
    game->playMode = 1;
    session->armies.at(1).detachmentFlags.front() = session->armies.at(2).detachmentFlags.front() = done;
    type.halfMovementRate = 4;
    const Unit & next = add(type, 0, {.x = 8, .y = 10});
    if (barrage)
    {
        battle->movingBarrageCount = 1;
        battle->movingBarrages.front() = {
            .weapon = &gun,
            .centre = {.x = 6, .y = 6},
            .owner = 1,
            .stage = MovingBarrageStage::Dormant,
        };
    }
    endPlayerPhase(*game);
    REQUIRE(session->turn == 2);
    REQUIRE(battle->activity.is(BattleActivity::MovingBarrages) == barrage);
    CHECK(session->selected == (barrage ? 0 : session->unitIndex(next)));
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_RestartSelectionAfterSkippingEveryOpponent", "[battle][phase]")
{
    target->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    const Unit & second = add(type, 0, {.x = 8, .y = 10});
    passPhase(*game);
    REQUIRE(session->currentPlayer == 0);
    CHECK(session->selected == session->unitIndex(second));
    CHECK(battle->activity.idle());
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_EndTheBattle_If_OnlyParkedStrikeCraftRemainOnOneSide", "[battle][phase]")
{
    session->currentPlayer = session->selected = 1;
    type.flags = unit_type_flag::flyer | unit_type_flag::strikeCraft;
    shooter->flags = unit_flag::flyer | unit_flag::strikeCraft | unit_flag::destroyed;
    shooter->position = {.x = 0, .y = -2};
    third->flags |= unit_flag::destroyed;
    passPhase(*game);
    REQUIRE(session->currentPlayer == 0);
    CHECK(session->review == 1);
    CHECK(moraleScore(0) == 0);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_ReturnToTheDefeatedPlayerForReview", "[battle][phase]")
{
    session->currentPlayer = 1;
    session->selected = 1;
    shooter->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    passPhase(*game);
    REQUIRE(session->review == 1);
    CHECK(session->currentPlayer == 0);
    CHECK(battle->activity.is(BattleActivity::Handover));
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_StopWhenTheReviewClosesTheBattle", "[battle][phase]")
{
    game->playMode = 1;
    session->review = 1;
    game->root = FL_TEST_DIRECTORY;
    recordEvents();
    endPlayerPhase(*game);
    REQUIRE(std::ranges::count(events, Event{battle_event::ReviewEnded{}}) == 1);
    CHECK_FALSE(session->battle);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_NotDeductObjectivePointsDuringReview", "[battle][phase]")
{
    session->review = 1;
    contest(*shooter);
    passPhase(*game);
    REQUIRE(session->currentPlayer == 1);
    CHECK(moraleScore(1) == 100);
}

TEST_CASE_METHOD(ThreeArmies, "AnnouncePhase_Should_SkipTheComputersHandoverDuringReview", "[battle][phase]")
{
    session->review = 1;
    session->currentPlayer = 1;
    battle->activity.handOver();
    announcePhase(*game);
    CHECK(battle->activity.idle());
    CHECK_FALSE(battle->awaitingStart);
}

TEST_CASE_METHOD(ThreeArmies, "AnnouncePhase_Should_WaitForThePlayerDuringReview", "[battle][phase]")
{
    session->review = 1;
    battle->activity.handOver();
    recordEvents();
    announcePhase(*game);
    CHECK(battle->awaitingStart);
    CHECK(std::ranges::count(events, Event{battle_event::PhaseAnnounced{}}) == 1);
}

TEST_CASE_METHOD(ThreeArmies, "EndPlayerPhase_Should_WaitForTheVerdictBeforeStartingANewTurn", "[battle][phase]")
{
    game->playMode = 1;
    target->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    game->events.add(
        [this](const Event & event)
        {
            if (std::holds_alternative<battle_event::BattleDecided>(event))
            {
                battle->awaitingAnswer = true;
            }
        });
    recordEvents();
    endPlayerPhase(*game);
    REQUIRE(battle->awaitingAnswer);
    CHECK(session->turn == 1);
    CHECK(std::ranges::count(events, Event{battle_event::AutosaveDue{}}) == 0);
}

TEST_CASE_METHOD(ThreeArmies, "PassPhase_Should_DeclareADraw_If_BothSidesAreEliminated", "[battle][phase]")
{
    game->playMode = 1;
    shooter->flags |= unit_flag::destroyed;
    target->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    recordEvents();
    passPhase(*game);
    CHECK(std::ranges::count(events, Event{battle_event::BattleDecided{}}) == 1);
}
