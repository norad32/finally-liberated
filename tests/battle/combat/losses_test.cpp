#include "battle/combat/losses.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_feedback.hpp"
#include "support/two_units.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>

namespace
{

struct Losses : test_support::TwoUnits
{
    UnitType transportType{.cost = 60, .flags = unit_type_flag::transport, .transportCapacity = 2};
    UnitType troops{.cost = 40, .flags = unit_type_flag::infantry};

    Losses()
    {
        session->armies.front().moraleScore = 200;
        shooter->unitType = &transportType;
    }

    Unit & board(int order)
    {
        Unit & squad = add(troops, 0, shooter->position);
        squad.flags = unit_flag::squad | unit_flag::done | unit_flag::embarked;
        squad.squadMemberDelays = {1, 1, 1, 1, 1};
        squad.transportId = shooter->id;
        squad.passengerOrder = order;
        return squad;
    }
};

bool lost(const Unit & unit)
{
    return (unit.flags & unit_flag::destroyed) != 0U;
}

} // namespace

TEST_CASE_METHOD(Losses, "RoutLoss_Should_RemoveWholeSquad", "[battle][losses]")
{
    shooter->unitType = &troops;
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays = {1, 1, 1, 1, 1};
    routLoss(*game, *shooter);
    CHECK(shooter->squadMemberDelays == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(Losses, "RoutLoss_Should_LosePassengersWithTheirTransport", "[battle][losses]")
{
    const Unit & first = board(1);
    const Unit & second = board(2);
    routLoss(*game, *shooter);
    CHECK((lost(first) && lost(second)));
}

TEST_CASE_METHOD(Losses, "RoutLoss_Should_SubtractCostOfTransportAndPassengers", "[battle][losses]")
{
    add(troops, 0, {.x = 2, .y = 2});
    board(1);
    routLoss(*game, *shooter);
    CHECK(session->armies.front().moraleScore == 100);
}

TEST_CASE_METHOD(Losses, "RoutLoss_Should_KeepEnemyPassengersAlive", "[battle][losses]")
{
    routLoss(*game, *shooter);
    CHECK_FALSE(lost(*target));
}

TEST_CASE_METHOD(Losses, "RoutLoss_Should_LeaveNoBody", "[battle][losses]")
{
    routLoss(*game, *shooter);
    CHECK(battle->lossCount == 0);
}

TEST_CASE_METHOD(Losses, "RoutLoss_Should_LosePassengersOfCarriedTransport", "[battle][losses]")
{
    Unit & inner = board(1);
    inner.unitType = &transportType;
    Unit & squad = board(1);
    squad.transportId = inner.id;
    routLoss(*game, *shooter);
    CHECK(lost(squad));
}

namespace
{

struct Crash : test_support::BattleFeedback
{
    UnitTiming timing;

    Crash()
    {
        game->session.units.front().timing = &timing;
        game->session.battle->losses.front() = Loss{.fallingMs = 20, .crashingUnit = 1};
    }
};

} // namespace

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_PlayExplosionAtTouchdown", "[battle][feedback]")
{
    REQUIRE(combat::advanceCrash(*game, 0, 20));
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "death_sound:1", .key = 3029, .volume = 57, .pan = 64});
}

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_StaySilentBeforeTouchdown", "[battle][feedback]")
{
    REQUIRE_FALSE(combat::advanceCrash(*game, 0, 19));
    CHECK(samples.empty());
}
