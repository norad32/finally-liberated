#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "support/skirmish.hpp"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

namespace
{

struct Casualties : test_support::Skirmish
{
    UnitType carrier{.price = 60, .flags = unit_type_flag::transport, .category = 2};
    UnitType troops{.price = 40, .flags = unit_type_flag::infantry};

    Casualties()
    {
        session->points = 200;
        shooter->unitType = &carrier;
        session->detachmentFlags = {};
    }

    Unit & board(int order)
    {
        Unit & squad = add(troops, 0, shooter->position);
        squad.flags = unit_flag::squad | unit_flag::cargo | unit_flag::embarked;
        squad.rolls = {1, 1, 1, 1, 1};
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
    shooter->rolls = {1, 1, 1, 1, 1};
    withdrawLoss(game.get(), shooter);
    CHECK(shooter->rolls == std::array<uint8_t, 5>{});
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
    CHECK(session->points == 100);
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
