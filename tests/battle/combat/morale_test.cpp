#include "fl/battle/army.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/two_units.hpp"
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>

namespace
{

struct Morale : test_support::TwoUnits
{
    DetachmentCard card{.cost = 100, .count = 1, .unitTypes = {&foe}};
    int16_t * losses = &session->armies.at(1).losses.front();

    Morale()
    {
        session->armyCount = 2;
        session->currentPlayer = 1;
        session->armies.at(1).cards.front() = &card;
        session->armies.at(1).baseline.front() = 100;
    }

    [[nodiscard]] bool isRouted() const { return (target->flags & unit_flag::routed) != 0U; }
};

} // namespace

TEST_CASE_METHOD(Morale, "FinishTurn_Should_StartRout_If_LossesExceedEveryRoll", "[battle][morale]")
{
    *losses = 201;
    finishTurn(*game);
    CHECK(isRouted());
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_EndRout_If_LossesAreLight", "[battle][morale]")
{
    *losses = GENERATE(int16_t{21}, int16_t{24}, int16_t{25});
    CAPTURE(*losses);
    target->flags = unit_flag::routed;
    finishTurn(*game);
    CHECK_FALSE(isRouted());
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_RecoverPartOfTheLosses", "[battle][morale]")
{
    struct Recovery
    {
        int16_t before;
        int16_t after;
    };
    const auto recovery = GENERATE(Recovery{19, 0}, Recovery{20, 0}, Recovery{21, 0}, Recovery{22, 2}, Recovery{201, 180});
    CAPTURE(recovery.before);
    *losses = recovery.before;
    finishTurn(*game);
    CHECK(*losses == recovery.after);
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_HoldTheLine_If_MoraleSupportIsNear", "[battle][morale]")
{
    const int distance = GENERATE(2, 9, 10, 11);
    CAPTURE(distance);
    const UnitType moraleSupport{.flags = unit_type_flag::moraleSupport};
    add(moraleSupport, 1, {.x = 10, .y = 14 - distance}).detachment = 1;
    *losses = 75;
    target->flags = unit_flag::routed;
    finishTurn(*game);
    CHECK(isRouted() == (distance == 11));
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_ClearLosses_If_DetachmentFlies", "[battle][morale]")
{
    foe.flags = unit_type_flag::strikeCraft;
    *losses = 201;
    finishTurn(*game);
    CHECK(*losses == 0);
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_IgnoreMoraleSupportFromEmbarkedUnits", "[battle][morale]")
{
    const UnitType support{.flags = unit_type_flag::moraleSupport};
    auto & passenger = add(support, 1, {.x = 10, .y = 15});
    passenger.detachment = 1;
    passenger.flags = unit_flag::embarked;
    *losses = 75;
    finishTurn(*game);
    CHECK(isRouted());
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_IgnoreMoraleSupportBeyondTheNorthernEdge", "[battle][morale]")
{
    const int row = GENERATE(-1, 0, 1);
    CAPTURE(row);
    target->position.y = 4;
    const UnitType support{.flags = unit_type_flag::moraleSupport};
    add(support, 1, {.x = 10, .y = row}).detachment = 1;
    *losses = 75;
    finishTurn(*game);
    CHECK(isRouted() == (row < 0));
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_PreserveAnEarlierRoutOnAFailedRollWithoutFreshLosses", "[battle][morale]")
{
    const bool routed = GENERATE(false, true);
    CAPTURE(routed);
    target->flags = routed ? unit_flag::routed : 0U;
    *losses = 100;
    finishTurn(*game);
    CHECK(isRouted() == routed);
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_TakeTheBetterMoraleRollAndAllowATie", "[battle][morale]")
{
    // Counters zero and one give 25 then 63, or 63 then 33.
    const auto counter = GENERATE(0U, 1U);
    const auto loss = GENERATE(int16_t{61}, int16_t{63}, int16_t{65});
    CAPTURE(counter, loss);
    game->random.counter = counter;
    foe.flags = unit_type_flag::moraleTrait;
    *losses = loss;
    finishTurn(*game);
    CHECK(isRouted() == (loss > 63));
}

TEST_CASE_METHOD(Morale, "FinishTurn_Should_ClearLossesWhenTheLastMemberHasDetached", "[battle][morale]")
{
    target->detached = true;
    *losses = 75;
    finishTurn(*game);
    CHECK(*losses == 0);
}
