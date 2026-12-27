#include "battle/combat/casualties.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/render/sprites.hpp"
#include "support/battle_feedback.hpp"
#include "support/skirmish.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>

namespace
{

struct Casualties : test_support::Skirmish
{
    UnitType carrier{.price = 60, .flags = unit_type_flag::transport, .category = 2};
    UnitType troops{.price = 40, .flags = unit_type_flag::infantry};

    Casualties()
    {
        session->armies.front().points = 200;
        shooter->unitType = &carrier;
    }

    Unit & board(int order)
    {
        Unit & squad = add(troops, 0, shooter->position);
        squad.flags = unit_flag::squad | unit_flag::cargo | unit_flag::embarked;
        squad.memberDelays = {1, 1, 1, 1, 1};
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

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_RemoveWholeSquad", "[battle][casualties]")
{
    shooter->unitType = &troops;
    shooter->flags = unit_flag::squad;
    shooter->memberDelays = {1, 1, 1, 1, 1};
    withdrawLoss(game.get(), shooter);
    CHECK(shooter->memberDelays == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_LosePassengersWithTheirTransport", "[battle][casualties]")
{
    const Unit & first = board(1);
    const Unit & second = board(2);
    withdrawLoss(game.get(), shooter);
    CHECK((lost(first) && lost(second)));
}

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_SubtractPriceOfTransportAndPassengers", "[battle][casualties]")
{
    add(troops, 0, {.x = 2, .y = 2});
    board(1);
    withdrawLoss(game.get(), shooter);
    CHECK(session->armies.front().points == 100);
}

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_KeepEnemyPassengersAlive", "[battle][casualties]")
{
    withdrawLoss(game.get(), shooter);
    CHECK_FALSE(lost(*target));
}

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_LeaveNoBody", "[battle][casualties]")
{
    withdrawLoss(game.get(), shooter);
    CHECK(battle->fallen_count == 0);
}

TEST_CASE_METHOD(Casualties, "WithdrawLoss_Should_LosePassengersOfCarriedTransport", "[battle][casualties]")
{
    Unit & inner = board(1);
    inner.unitType = &carrier;
    Unit & squad = board(1);
    squad.transportId = inner.id;
    withdrawLoss(game.get(), shooter);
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
        game->session.battle->fallen.front() = Fallen{.falling_ms = 20, .crashingUnit = 1};
    }
};

} // namespace

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_PlayExplosionAtTouchdown", "[battle][feedback]")
{
    REQUIRE(combat_effects::advanceCrash(*game, 0, 20));
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "death_sound:1", .key = 3029, .volume = 57, .pan = 64});
}

TEST_CASE_METHOD(Crash, "AdvanceCrash_Should_StaySilentBeforeTouchdown", "[battle][feedback]")
{
    REQUIRE_FALSE(combat_effects::advanceCrash(*game, 0, 19));
    CHECK(samples.empty());
}
