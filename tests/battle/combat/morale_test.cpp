#include "battle/combat/morale.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/runtime.hpp"
#include "support/skirmish.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

constexpr unsigned retreating = 0x10U;

struct Morale : test_support::Skirmish
{
    int16_t * losses = &session->armies.at(1).losses.front();

    Morale() { session->armies.at(1).baseline.front() = 100; }

    [[nodiscard]] bool retreats() const { return (target->flags & retreating) != 0U; }
};

} // namespace

TEST_CASE_METHOD(Morale, "CheckSuppression_Should_StartRetreat_If_LossesExceedEveryRoll", "[battle][morale]")
{
    *losses = 201;
    checkSuppression(*session, Dice{game->rng}, 1, 0);
    CHECK(retreats());
}

TEST_CASE_METHOD(Morale, "CheckSuppression_Should_EndRetreat_If_LossesAreLight", "[battle][morale]")
{
    *losses = 21;
    target->flags = retreating;
    checkSuppression(*session, Dice{game->rng}, 1, 0);
    CHECK_FALSE(retreats());
}

TEST_CASE_METHOD(Morale, "CheckSuppression_Should_RecoverPartOfTheLosses", "[battle][morale]")
{
    *losses = 201;
    checkSuppression(*session, Dice{game->rng}, 1, 0);
    CHECK(*losses == 180);
}

TEST_CASE_METHOD(Morale, "CheckSuppression_Should_HoldTheLine_If_MoraleSupportIsNear", "[battle][morale]")
{
    const UnitType moraleSupport{.flags = 0x20000000U};
    add(moraleSupport, 1, {.x = 10, .y = 16}).detachment = 1;
    *losses = 75;
    target->flags = retreating;
    checkSuppression(*session, Dice{game->rng}, 1, 0);
    CHECK_FALSE(retreats());
}

TEST_CASE_METHOD(Morale, "CheckSuppression_Should_ClearLosses_If_DetachmentFlies", "[battle][morale]")
{
    foe.flags = 0x4000U;
    *losses = 201;
    checkSuppression(*session, Dice{game->rng}, 1, 0);
    CHECK(*losses == 0);
}
