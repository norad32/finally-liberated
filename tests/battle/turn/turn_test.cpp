#include "battle/turn/turn.hpp"
#include "fl/battle.hpp"
#include "fl/battle/army.hpp"
#include "fl/game.hpp"
#include "support/skirmish.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>

namespace
{

constexpr unsigned spent = 0x80U;

// The human's army faces two Ork armies of the AI. Each has one unit.
struct ThreeArmies : test_support::Skirmish
{
    DetachmentCard card{.price = 100, .count = 1, .unitTypes = {&foe}};
    Unit * third = &add(foe, 2, {.x = 14, .y = 14});

    ThreeArmies()
    {
        session->flags = match_flag::quickBattle;
        session->army_count = 3;
        session->round = 1;
        session->armies.at(2).faction = faction_id::ork;

        for (Army & army : std::span{session->armies}.first(3))
        {
            army.points = 100;
            army.cards.front() = &card;
        }
    }

    // Place an objective next to a unit.
    void contest(const Unit & unit) const
    {
        Region & region = session->skirmish;
        region.objectives.front() = {static_cast<uint32_t>(unit.position.x), static_cast<uint32_t>(unit.position.y)};
        region.objective_count = 1;
        session->objective_owner.front() = -1;
    }

    [[nodiscard]] int points(int side) const { return session->armies.at(side).points; }
};

} // namespace

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_PassTurnToNextArmy", "[battle][turn]")
{
    advancePlayer(game.get());
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_SkipArmyWithoutUnits", "[battle][turn]")
{
    target->flags |= unit_flag::destroyed;
    advancePlayer(game.get());
    CHECK(session->turn == 2);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_StartNextRound_If_LastArmyIsDone", "[battle][turn]")
{
    session->turn = 2;
    advancePlayer(game.get());
    CHECK(session->turn == 0);
    CHECK(session->round == 2);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_ChargeOnlyIncomingArmy_If_EnemyHoldsObjective", "[battle][turn]")
{
    contest(*shooter);
    target->position = {.x = 10, .y = 20};
    third->position = {.x = 20, .y = 20};
    advancePlayer(game.get());
    CHECK(points(1) == 75);
    CHECK(points(2) == 100);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_SkipArmyWithoutOrders_If_ActivationsAlternate", "[battle][turn]")
{
    game->shared_turn = 1;
    session->armies.at(1).detachmentFlags.front() = spent;
    advancePlayer(game.get());
    CHECK(session->turn == 2);
    CHECK(session->round == 1);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_ChargeEveryAlly_If_AlternatingRoundEnds", "[battle][turn]")
{
    game->shared_turn = 1;
    contest(*shooter);
    target->position = {.x = 10, .y = 20};
    third->position = {.x = 20, .y = 20};
    session->armies.at(1).detachmentFlags.front() = session->armies.at(2).detachmentFlags.front() = spent;
    advancePlayer(game.get());
    CHECK(session->round == 2);
    CHECK(points(1) == 75);
    CHECK(points(2) == 75);
}

TEST_CASE_METHOD(ThreeArmies, "ScoreObjectives_Should_KeepObjective_If_TwoAlliesAreEquallyClose", "[battle][turn]")
{
    contest(*target);
    shooter->position = {.x = 2, .y = 2};
    third->position = target->position;
    std::array<int, 2> scores{};
    scoreObjectives(session, scores);
    CHECK(scores.at(1) == 25);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_RefreshIncomingArmy", "[battle][turn]")
{
    foe.speed = 4;
    target->digging = true;
    advancePlayer(game.get());
    CHECK(target->movement == 8);
    CHECK(third->movement == 0);
    CHECK(target->dugIn);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_FinishDetachmentsOfOutgoingArmy", "[battle][turn]")
{
    shooter->undo.valid = true;
    advancePlayer(game.get());
    CHECK((session->armies.front().detachmentFlags.front() & spent) != 0U);
    CHECK_FALSE(shooter->undo.valid);
}

TEST_CASE_METHOD(ThreeArmies, "CheckPlayer_Should_RemovePoints_If_ArmyHasNoUnits", "[battle][turn]")
{
    checkPlayer(session, 1);
    CHECK(session->armies.at(1).points == 100);
    target->flags |= unit_flag::destroyed;
    checkPlayer(session, 1);
    CHECK(session->armies.at(1).points == 0);
    CHECK(points(1) == 0);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndTurn_Should_EndTurn_If_DetachmentHasActed", "[battle][turn]")
{
    session->action_mode = 1;
    requestEndTurn(game.get());
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndTurn_Should_BeIgnored_If_ActionIsRunning", "[battle][turn]")
{
    session->action_mode = 1;
    battle->phase.move();
    requestEndTurn(game.get());
    CHECK(session->turn == 0);
}

TEST_CASE_METHOD(ThreeArmies, "RequestEndTurn_Should_BeIgnored_If_AiMoves", "[battle][turn]")
{
    session->action_mode = 1;
    session->turn = 1;
    requestEndTurn(game.get());
    CHECK(session->turn == 1);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_StartReview_If_OneTeamIsLeft", "[battle][turn]")
{
    // With alternating activations, every turn may end the battle.
    game->shared_turn = 1;
    target->flags |= unit_flag::destroyed;
    third->flags |= unit_flag::destroyed;
    advancePlayer(game.get());
    CHECK(session->review == 1);
}

TEST_CASE_METHOD(ThreeArmies, "AdvancePlayer_Should_ContinueBattle_If_TwoTeamsAreLeft", "[battle][turn]")
{
    game->shared_turn = 1;
    third->flags |= unit_flag::destroyed;
    advancePlayer(game.get());
    CHECK(session->review == 0);
}
