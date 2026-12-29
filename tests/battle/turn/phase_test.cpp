#include "battle/turn/scoring.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/region.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>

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

TEST_CASE_METHOD(ThreeArmies, "ScoreObjectives_Should_KeepObjective_If_TwoAlliesAreEquallyClose", "[battle][phase]")
{
    contest(*target);
    shooter->position = {.x = 2, .y = 2};
    third->position = target->position;
    std::array<int, 2> scores{};
    scoreObjectives(*session, scores);
    CHECK(scores.at(1) == 25);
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
