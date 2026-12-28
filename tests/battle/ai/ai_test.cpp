#include "battle/ai/ai.hpp"
#include "battle/ai/assessment.hpp"
#include "battle/turn/air_support.hpp"
#include "fl/battle/army.hpp"
#include "fl/battle/battlefield.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/state_hash.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>

namespace
{

// The AI moves the Orks. Its only gunner has the human's unit in range.
struct AiTurn : test_support::TwoUnits
{
    DetachmentCard cheap{.cost = 100, .count = 1, .unitTypes = {&foe}};
    DetachmentCard expensive{.cost = 200, .count = 1, .unitTypes = {&foe}};

    AiTurn()
    {
        session->flags = session_flag::quickBattle;
        session->currentPlayer = 1;
        session->search.routeCosts.allocate(size_t{size} * size);
        session->search.influence.allocate(size_t{size} * size);
        REQUIRE(session->search.routeCosts);
        REQUIRE(session->search.influence);
        battle->lastUnitIndex = -1;
        session->armies.front().moraleScore = session->armies.at(1).moraleScore = 100;
        session->armies.at(1).cards.front() = &expensive;
        type.armour.front() = foe.armour.front() = {10, 10, 10, 10, 10};
        foe.flags = unit_type_flag::vehicle;
        foe.count = 1;
        foe.weaponsInSlot.front() = 1;
        foe.baseHitChance.front() = 80;
        foe.weapon.front() = &gun;
        foe.halfMovementRate = 4;
        target->shotsRemaining = 1;
    }

    // The second detachment is cheaper than the first.
    Unit & addDetachment()
    {
        Unit & unit = add(foe, 1, {.x = 12, .y = 14});
        unit.detachment = 1;
        unit.shotsRemaining = 1;
        session->armies.at(1).cards.at(1) = &cheap;
        return unit;
    }

    [[nodiscard]] bool done(int detachment) const
    {
        return (session->armies.at(1).detachmentFlags.at(detachment) & detachment_flag::done) != 0U;
    }
};

} // namespace

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_FireAtEnemyInRange", "[battle][ai]")
{
    aiOrder(*game);
    CHECK(battle->shotCount == 1);
    CHECK(target->target == 0);
    CHECK(target->shotsRemaining == 0);
}

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_ChooseCheapestDetachment", "[battle][ai]")
{
    const Unit & second = addDetachment();
    aiOrder(*game);
    CHECK(session->selected == session->unitIndex(second));
}

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_ChooseMostExpensiveDetachment_If_ActivationsAlternate", "[battle][ai]")
{
    game->playMode = 1;
    addDetachment();
    aiOrder(*game);
    CHECK(session->selected == session->unitIndex(*target));
}

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_FinishDetachment_If_ItCanDoNothing", "[battle][ai]")
{
    target->shotsRemaining = 0;
    aiOrder(*game);
    CHECK(done(0));
    CHECK(session->currentPlayer == 1);
}

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_EndPhase_If_EveryDetachmentIsFinished", "[battle][ai]")
{
    session->armies.at(1).detachmentFlags.front() = detachment_flag::done;
    aiOrder(*game);
    CHECK(session->currentPlayer == 0);
}

TEST_CASE_METHOD(AiTurn, "AiOrder_Should_ApproachEnemy_If_OutOfRange", "[battle][ai]")
{
    session->zoom = 2; // The whole map is in view, so the camera stays where it is.
    gun.range = 3;
    target->position = {.x = 10, .y = 18};
    target->movementPoints = 4;
    aiOrder(*game);
    const Position goal = target->route.goal;
    CHECK(battle->shotCount == 0);
    CHECK(staggeredDistance(goal.x, goal.y, shooter->position.x, shooter->position.y) < 8);
}

TEST_CASE_METHOD(AiTurn, "Recall_Should_TakeFlyerOffTheMap", "[battle][ai]")
{
    battle->airStrikeUnit = target;
    air_support::recall(*game);
    CHECK(battle->airStrikeUnit == nullptr);
    CHECK((target->flags & unit_flag::destroyed) != 0U);
    CHECK(target->position.y == -2);
    CHECK(session->viewOf(*target).returning.remaining > 0);
}

TEST_CASE_METHOD(AiTurn, "AssessUnit_Should_ChangeNothing", "[battle][ai]")
{
    battle->bank = weapon_bank::oneShot;
    const uint64_t before = stateHash(*session, game->random);
    const Assessment assessment = assessUnit(*session, Dice{game->random}, *target);
    CHECK(assessment.target == 0);
    CHECK(assessment.rating.score > 0);
    CHECK(target->target == -1);
    CHECK(battle->bank == weapon_bank::oneShot);
    CHECK(stateHash(*session, game->random) == before);
}

TEST_CASE_METHOD(AiTurn, "AssessUnit_Should_MarkUnitDone_If_ItCanNeitherMoveNorReachAnEnemy", "[battle][ai]")
{
    target->shotsRemaining = 0;
    target->movementPoints = 0;
    CHECK(assessUnit(*session, Dice{game->random}, *target).total == 0);
    target->shotsRemaining = 1;
    session->units.front().flags |= unit_flag::destroyed;
    CHECK(assessUnit(*session, Dice{game->random}, *target).holds);
}
