#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/deflector_shield.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/simulation.hpp"
#include "fl/battle/timing.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "support/battle_feedback.hpp"
#include "support/impact.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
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
        shooter->position.y = 2;
        Tile * exit = mapTile(session->map, 10, 1);
        REQUIRE(exit);
        *exit = {.terrain = board::impassableTerrain, .feature = 0xf0};
    }

    void leave()
    {
        shooter->flags |= unit_flag::routed;
        battle->activity.moveRoutedUnits();
        REQUIRE(dispatchActivity(*game) == BattleActivityResult::Continue);
        REQUIRE(shooter->isDestroyed());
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

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_RemoveWholeSquad", "[battle][losses]")
{
    shooter->unitType = &troops;
    shooter->flags = unit_flag::squad;
    shooter->squadMemberDelays = {1, 1, 1, 1, 1};
    leave();
    CHECK(shooter->squadMemberDelays == std::array<uint8_t, 5>{});
}

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_LosePassengersWithTheirTransport", "[battle][losses]")
{
    const Unit & first = board(1);
    const Unit & second = board(2);
    leave();
    CHECK((lost(first) && lost(second)));
}

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_SubtractCostOfTransportAndPassengers", "[battle][losses]")
{
    add(troops, 0, {.x = 2, .y = 2});
    board(1);
    leave();
    CHECK(session->armies.front().moraleScore == 100);
}

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_KeepEnemyPassengersAlive", "[battle][losses]")
{
    const Unit & transport = add(transportType, 1, target->position);
    target->flags |= unit_flag::embarked;
    target->transportId = transport.id;
    target->passengerOrder = 1;
    board(2);
    leave();
    CHECK_FALSE(lost(*target));
}

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_LeaveNoBody", "[battle][losses]")
{
    leave();
    CHECK(battle->lossCount == 0);
}

TEST_CASE_METHOD(Losses, "DispatchActivity_Should_LosePassengersOfCarriedTransport", "[battle][losses]")
{
    Unit & inner = board(1);
    inner.unitType = &transportType;
    Unit & squad = board(1);
    squad.transportId = inner.id;
    leave();
    CHECK(lost(squad));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_RemoveTheDestroyedDragstersShield", "[battle][losses]")
{
    foe.key = unit_key::dragster;
    rebuildDeflectorShields(*session);
    const Tile * tile = mapTile(session->map, 10, 13);
    REQUIRE(tile);
    REQUIRE((tile->feature & 8U) != 0U);
    recordEvents();
    hit();
    REQUIRE(destroyed());
    CHECK((tile->feature & 8U) == 0U);
    CHECK(std::ranges::count(events, Event{battle_event::DeflectorShieldLost{.unitIndex = 1}}) == 1);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_RecordTheLostSquadMemberAtTheLastWalkingPosition",
                 "[battle][losses]")
{
    makeSquad();
    target->arrived = true;
    target->squadMembers.front() = {.x = 313, .y = 459};
    game->random.counter = 0;
    hit();
    REQUIRE(battle->recordedCount == 1);
    CHECK(battle->losses.front().x == 313);
    CHECK(battle->losses.front().y == 459);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_PreserveCoverInTheFallingPose", "[battle][losses]")
{
    const bool covered = GENERATE(false, true);
    CAPTURE(covered);
    makeSquad();
    target->squadMembersEntrenched = covered;
    hit();
    REQUIRE(battle->recordedCount == 1);
    CHECK(((static_cast<unsigned>(battle->losses.front().frame) & 0x1000U) != 0U) == covered);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_LeaveTheTileOpenForAVehicleWithNoWreck", "[battle][losses]")
{
    foe.flags = unit_type_flag::vehicle | unit_type_flag::noWreck;
    hit();
    REQUIRE(destroyed());
    const Tile * tile = mapTile(session->map, 10, 14);
    REQUIRE(tile);
    CHECK_FALSE(tile->sealed);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_ReportAWreckOnlyForLayeredVehicles", "[battle][losses]")
{
    const int layers = GENERATE(1, 2);
    CAPTURE(layers);
    timing->layers = layers;
    recordEvents();
    hit();
    REQUIRE(destroyed());
    CHECK(std::ranges::count(events, Event{battle_event::VehicleWrecked{.unitIndex = 1, .lossIndex = 0}}) == layers - 1);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_RecordCavalryImmediatelyWithoutIgnitingAWreck",
                 "[battle][losses]")
{
    foe.flags = 0x30U;
    recordEvents();
    hit();
    REQUIRE(destroyed());
    CHECK(battle->recordedCount == 1);
    CHECK_FALSE(std::ranges::contains(events, Event{battle_event::WreckIgnited{.lossIndex = 0}}));
}

namespace
{

struct Crash : test_support::BattleFeedback
{
    UnitTiming timing;

    Crash()
    {
        game->session.units.front().timing = &timing;
        game->session.battle->lossCount = 1;
        game->session.battle->losses.front() = Loss{.fallingMs = 20, .crashingUnit = 1};
    }
};

} // namespace

TEST_CASE_METHOD(Crash, "AdvanceProjectiles_Should_PlayExplosionAtTouchdown", "[battle][feedback]")
{
    advanceProjectiles(*game, 20);
    REQUIRE(game->session.battle->recordedCount == 1);
    REQUIRE(samples.size() == 1);
    CHECK(samples.front() == test_support::Sample{.site = "death_sound:1", .key = 3029, .volume = 57, .pan = 64});
}

TEST_CASE_METHOD(Crash, "AdvanceProjectiles_Should_StaySilentBeforeTouchdown", "[battle][feedback]")
{
    advanceProjectiles(*game, 19);
    REQUIRE(game->session.battle->recordedCount == 0);
    CHECK(samples.empty());
}

TEST_CASE_METHOD(Crash, "AdvanceProjectiles_Should_EndTheUnitOnly_If_TheSelectedFlyerCrashes", "[battle][losses]")
{
    const int selection = GENERATE(-1, 0, 1);
    CAPTURE(selection);
    game->session.count = 2;
    game->session.units.at(1).unitType = &type;
    game->session.selected = selection == 1 ? 1 : 0;
    game->session.battle->noSelection = selection == -1;
    advanceProjectiles(*game, 20);
    CHECK(game->session.battle->activity.is(selection == 0 ? BattleActivity::UnitDone : BattleActivity::Pause));
}
