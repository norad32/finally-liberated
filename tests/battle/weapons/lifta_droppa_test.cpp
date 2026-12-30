#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>
#include <variant>

namespace
{

struct Lifta : test_support::Impact
{
    Lifta()
    {
        shooter->position.facing = board::standing(4);
        gun.flags = lifta;
        foe.flags = unit_type_flag::vehicle;
    }

    void fire(uint32_t counter)
    {
        game->random.counter = counter;
        REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    }
};

} // namespace

TEST_CASE_METHOD(Lifta, "Fire_Should_SendOneBeamPastAMissedTarget", "[battle][lifta_droppa]")
{
    fire(3);
    REQUIRE(battle->shotCount == 1);
    REQUIRE(std::holds_alternative<LiftBeam>(battle->shots.front().data));
    CHECK(std::get<LiftBeam>(battle->shots.front().data).missed);
    CHECK(target->position.y == 14);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_NeverLiftATitan", "[battle][lifta_droppa]")
{
    const bool computer = GENERATE(false, true);
    CAPTURE(computer);
    if (computer)
    {
        setOnlyHuman(*session, 1);
    }
    makeTitan();
    fire(0);
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_RequireALowerRollToLiftAWalkerOrSuperHeavy", "[battle][lifta_droppa]")
{
    const auto unitClass = GENERATE(UnitClass::Walker, UnitClass::SuperHeavy);
    const auto counter = GENERATE(5U, 1U);
    CAPTURE(unitClass, counter);
    foe.flags = static_cast<uint32_t>(unitClass) << 4U;
    fire(counter);
    CHECK(battle->shotCount == (counter == 5U ? 2 : 1));
}

TEST_CASE_METHOD(Lifta, "Fire_Should_LiftAVehicleOnTheThirdFaceOfTheDie", "[battle][lifta_droppa]")
{
    fire(1);
    REQUIRE(battle->shotCount == 2);
    CHECK(battle->shots.at(1).isLifting());
}

TEST_CASE_METHOD(Lifta, "Fire_Should_SendTwoToTenBeamsAccordingToRange", "[battle][lifta_droppa]")
{
    struct Example
    {
        int distance;
        int beams;
    };
    const auto example =
        GENERATE(Example{2, 2}, Example{5, 2}, Example{6, 3}, Example{19, 9}, Example{20, 10}, Example{22, 10});
    CAPTURE(example.distance);
    shooter->position.y = -3;
    target->position.y = -3 + example.distance;
    gun.range = 24;
    fire(0);
    CHECK(battle->shotCount == example.beams);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_SpaceTheBeamsByThreeHundredAndTwentyMilliseconds", "[battle][lifta_droppa]")
{
    target->position.y = 16;
    fire(0);
    REQUIRE(battle->shotCount == 3);
    CHECK(battle->shots.front().flight.delay == 100);
    CHECK(battle->shots.at(1).flight.delay == 420);
    CHECK(battle->shots.at(2).flight.delay == 740);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_KeepTheLandingInsideTheLastPlayableRow", "[battle][lifta_droppa]")
{
    const int row = GENERATE(14, 15);
    CAPTURE(row);
    target->position.y = row;
    fire(0);
    REQUIRE(battle->shotCount == 2);
    CHECK(target->position.y == 15);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_ScatterTheLiftedVehicleTwoTilesEast", "[battle][lifta_droppa]")
{
    fire(6);
    CHECK(target->position.x == 14);
    CHECK(target->position.y == 14);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_DropTheVehicleWhereItStarted_If_TheLandingTileIsSealed", "[battle][lifta_droppa]")
{
    Tile * destination = mapTile(session->map, 14, 14);
    REQUIRE(destination);
    destination->sealed = true;
    fire(6);
    REQUIRE(battle->shotCount == 2);
    CHECK(target->position.x == 10);
    CHECK(target->position.y == 14);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_DropTheVictimOntoANearbyEnemy", "[battle][lifta_droppa]")
{
    add(foe, 1, {.x = 12, .y = 14});
    fire(10);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == 2);
    CHECK(target->position.x == 12);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_ScatterOnlyToAClearLanding_If_TheCollisionRollFails", "[battle][lifta_droppa]")
{
    const int column = GENERATE(8, 12);
    CAPTURE(column);
    add(foe, 1, {.x = column, .y = 14});
    fire(0);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == -1);
    CHECK(sameTile(target->position, column == 8 ? Position{13, 15} : Position{10, 14}));
}

TEST_CASE_METHOD(Lifta, "Fire_Should_IgnoreFriendlyUnitsWhileChoosingALandingVictim", "[battle][lifta_droppa]")
{
    add(type, 0, {.x = 12, .y = 14});
    fire(10);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == -1);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_OnlyDropOntoEquallyOrMoreLightlyArmouredUnits", "[battle][lifta_droppa]")
{
    UnitType nearby = foe;
    foe.armour.at(1).at(2) = 10;
    const auto armour = GENERATE(as<uint8_t>{}, 9, 10, 11);
    CAPTURE(armour);
    nearby.armour.at(1).at(2) = armour;
    add(nearby, 1, {.x = 12, .y = 14});
    fire(10);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == (armour == 11 ? -1 : 2));
}

TEST_CASE_METHOD(Lifta, "Fire_Should_ChooseTheSecondLandingVictimOnAnOddRoll", "[battle][lifta_droppa]")
{
    add(foe, 1, {.x = 12, .y = 14});
    add(foe, 1, {.x = 8, .y = 14});
    fire(9);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == 3);
}

TEST_CASE_METHOD(Lifta, "Fire_Should_IgnoreAnUnplacedUnitOnTheLandingTile", "[battle][lifta_droppa]")
{
    auto & other = add(foe, 1, {.x = 12, .y = 14});
    other.unplaced = GENERATE(false, true);
    CAPTURE(other.unplaced);
    fire(10);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == (other.unplaced ? -1 : 2));
}

TEST_CASE_METHOD(Lifta, "Fire_Should_KeepTheLastFriendlyUnit_If_NoEnemyQualifiesForTheDrop", "[battle][lifta_droppa]")
{
    add(type, 0, {.x = 9, .y = 13});
    fire(10);
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).collision == 2);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_ReleaseABeamAfterItsVictimIsDestroyed", "[battle][weapons]")
{
    land(lifta).data = LiftBeam{.last = true};
    target->flags |= unit_flag::destroyed;
    resolve();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_ReleaseTheFirstBeamAfterOneHundredMilliseconds", "[battle][lifta_droppa]")
{
    fire(0);
    REQUIRE(battle->shotCount == 2);
    advanceProjectiles(*game, 99);
    REQUIRE(battle->shotCount == 2);
    advanceProjectiles(*game, 1);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_StartTheGlow_If_TheFirstBeamArrives", "[battle][lifta_droppa]")
{
    const bool wide = GENERATE(false, true);
    CAPTURE(wide);
    if (wide)
    {
        foe.flags |= unit_type_flag::wide;
    }
    battle->timing.liftBeam.front() = {.ms = {10, 20}, .count = 2};
    battle->timing.liftBeam.back() = {.ms = {20, 10}, .count = 2};
    fire(0);
    advanceProjectiles(*game, 100);
    REQUIRE(battle->shotCount == 1);
    resolve();
    advanceProjectiles(*game, 10);
    CHECK(std::get<LiftBeam>(battle->shots.front().data).glowFrame == (wide ? 0 : 1));
    advanceProjectiles(*game, 20);
    CHECK(std::get<LiftBeam>(battle->shots.front().data).glowFrame == 0);
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_KeepTheGlowOnTheLiftedUnit", "[battle][lifta_droppa]")
{
    land(lifta).data = LiftBeam{.first = true};
    auto & other = land(lifta);
    other.target = 0;
    other.flight.remaining = 100;
    other.data = LiftBeam{.last = true};
    auto & middle = land(lifta);
    middle.flight.remaining = 100;
    middle.data = LiftBeam{};
    resolve();
    REQUIRE(battle->shotCount == 2);
    CHECK(std::get<LiftBeam>(battle->shots.front().data).glowDelay == 0);
    CHECK(std::get<LiftBeam>(battle->shots.at(1).data).glowDelay == 0);
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_KeepTheVehicleAliveUntilItsDropEnds", "[battle][lifta_droppa]")
{
    const bool vertical = GENERATE(false, true);
    CAPTURE(vertical);
    timing->drive.front().front() = {.steps = {{{.ms = 10}}}, .count = 1};
    auto & beam = land(lifta);
    beam.data = LiftBeam{.last = true};
    beam.tile = vertical ? Position{.x = 10, .y = 13} : Position{.x = 9, .y = 14};
    advanceProjectiles(*game, 20);
    REQUIRE_FALSE(destroyed());
    REQUIRE(battle->shotCount == 1);
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_DestroyTheWholeLiftedSquad", "[battle][lifta_droppa]")
{
    makeSquad();
    land(lifta).data = LiftBeam{.last = true};
    advanceProjectiles(*game, 100);
    CHECK(squadMembers() == 0);
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_StartACrashForADroppedFlyer", "[battle][lifta_droppa]")
{
    std::ranges::for_each(timing->crash, [](auto & steps) { steps.fill({.ms = 10}); });
    foe.flags = unit_type_flag::flyer;
    target->flags |= unit_flag::flyer;
    target->altitude = board::elevationStep;
    land(lifta).data = LiftBeam{.last = true};
    resolve();
    resolve();
    CHECK(battle->activity.is(BattleActivity::FlyerCrashing));
}

TEST_CASE_METHOD(Lifta, "AdvanceProjectiles_Should_CheckForBuildingsAtTheSquadsLandingPixel", "[battle][lifta_droppa]")
{
    makeSquad();
    target->position = {.x = 0, .y = 0};
    const int row = GENERATE(0, 16);
    CAPTURE(row);
    constexpr std::array<uint8_t, 8> anchor{};
    auto & map = session->map;
    map.objects.allocate(1);
    REQUIRE(map.objects);
    map.buildings = 1;
    auto & building = map.objects.at(0);
    building.y = static_cast<int16_t>(row);
    building.damage = 1;
    building.footprint = {.p = anchor.data(), .left = anchor.size()};
    recordEvents();
    land(lifta).data = LiftBeam{.last = true};
    advanceProjectiles(*game, 100);
    const auto collapsed = std::ranges::any_of(
        events, [](const Event & event) { return std::holds_alternative<battle_event::BuildingCollapsed>(event); });
    CHECK(collapsed == (row == 16));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_KillVictim_If_LiftedUnitFalls", "[battle][weapons]")
{
    land(lifta).data = LiftBeam{.last = true};
    resolve();
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_KillUnitBelow_If_LiftedUnitFallsOnIt", "[battle][weapons]")
{
    land(lifta).data = LiftBeam{.last = true, .collision = 0};
    resolve();
    resolve();
    CHECK((shooter->flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_KillWholeSquadBelow_If_LiftedUnitFallsOnIt",
                 "[battle][weapons]")
{
    const UnitType infantry{.cost = 100, .flags = unit_type_flag::infantry};
    Unit & squad = add(infantry, 0, target->position);
    squad.flags |= unit_flag::squad;
    squad.squadMemberDelays = {1, 1, 1, 1, 1};
    land(lifta).data = LiftBeam{.last = true, .collision = session->unitIndex(squad)};
    resolve();
    resolve();
    CHECK((squad.flags & unit_flag::destroyed) != 0U);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_LeaveWreckWhereFallEnds_If_VehicleIsLifted",
                 "[battle][weapons]")
{
    // Two 15-pixel steps cover most of the 32 pixels to the next column.
    target->position = {.x = 9, .y = 14};
    Projectile & lift = land(lifta);
    lift.data = LiftBeam{.last = true};
    lift.tile = {.x = 10, .y = 14};

    for (int i = 0; (i < 10) && !destroyed(); i++)
    {
        advanceProjectiles(*game, 100);
    }

    REQUIRE(battle->lossCount == 1);
    CHECK(battle->losses.front().x == (10 * board::tilePixels) - 30);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_SpareTarget_If_LiftaBeamMisses", "[battle][weapons]")
{
    land(lifta).data = LiftBeam{.missed = true};
    resolve();
    CHECK(battle->shotCount == 0);
    CHECK_FALSE(destroyed());
}
