#include "fl/battle/army.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/battle_order.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/effects.hpp"
#include "fl/battle/map.hpp"
#include "fl/battle/state.hpp"
#include "fl/battle/unit.hpp"
#include "fl/io/catalogue.hpp"
#include "support/impact.hpp"
#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <memory>

TEST_CASE_METHOD(test_support::Impact,
                 "Fire_Should_KeepTheFirstHit_If_TheDeflectorShieldTurnsTheSecondShot",
                 "[battle][weapons]")
{
    const bool shielded = GENERATE(false, true);
    CAPTURE(shielded);
    makeSquad();
    gun.rateOfFire = 2;
    gun.flags = weapon_flag::ignoresCover;
    type.baseHitChance.front() = 120;
    shooter->position.facing = board::standing(4);
    battle->deflectorShields = shielded;
    Tile * tile = mapTile(session->map, 10, 12);
    REQUIRE(tile);
    tile->feature = 8;
    game->random.counter = 8;
    REQUIRE(submit(*game, battle_order::Fire{.target = 1}));
    REQUIRE(battle->shotCount == 1);
    finishVolley();
    CHECK(squadMembers() == (shielded ? 4 : 3));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DestroyVehicle_If_ShotPenetrates", "[battle][weapons]")
{
    hit();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DestroyAVehicleOnAPenetratingSnapperHit", "[battle][weapons]")
{
    land(weapon_flag::specialClass | 5U).land(combat::ImpactResult::Penetrated);
    resolve();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_KillOneSquadMemberPerHit", "[battle][weapons]")
{
    makeSquad();
    auto & shot = land();
    shot.land(combat::ImpactResult::Penetrated);
    shot.hits = 3;
    resolve();
    CHECK(squadMembers() == 2);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_StopCountingLossesAfterTheLastSquadMember",
                 "[battle][weapons]")
{
    const int hits = GENERATE(4, 5, 6);
    CAPTURE(hits);
    makeSquad();
    auto & shot = land();
    shot.land(combat::ImpactResult::Penetrated);
    shot.hits = hits;
    resolve();
    CHECK(battle->lossCount == (hits == 4 ? 4 : 5));
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_KillOneSquadMemberPerVolley_If_SquadRidesBikes",
                 "[battle][weapons]")
{
    makeSquad();
    foe.flags = 0x80U;
    auto & shot = land();
    shot.land(combat::ImpactResult::Penetrated);
    shot.hits = 3;
    resolve();
    CHECK(squadMembers() == 4);
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_LeaveTargetIntact_If_ArmourHolds", "[battle][weapons]")
{
    hit(combat::ImpactResult::Stopped);
    CHECK_FALSE(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_ShakeDetachment_If_ArmourBarelyHolds", "[battle][weapons]")
{
    hit(combat::ImpactResult::Stopped);
    CHECK(session->armies.at(1).losses.front() > 0);
}

TEST_CASE_METHOD(test_support::Impact,
                 "AdvanceProjectiles_Should_ChargeLossOnlyAboveTheStoppedShotThreshold",
                 "[battle][weapons]")
{
    const auto armour = GENERATE(as<uint8_t>{}, 72, 73, 74);
    CAPTURE(armour);
    gun.penetration = 49;
    foe.armour.fill({armour, armour, armour, armour, armour});
    hit(combat::ImpactResult::Stopped);
    CHECK((session->armies.at(1).losses.front() > 0) == (armour < 73));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_WearDownTitan", "[battle][weapons]")
{
    makeTitan();
    hit();
    CHECK((!destroyed() && (target->hitsTaken == 1)));
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_DestroyTitan_If_HullIsSpent", "[battle][weapons]")
{
    makeTitan();
    target->hitsTaken = 9;
    hit();
    CHECK(destroyed());
}

TEST_CASE_METHOD(test_support::Impact, "AdvanceProjectiles_Should_CrashFlyer_If_Destroyed", "[battle][weapons]")
{
    std::ranges::for_each(timing->crash, [](auto & steps) { steps.fill({.ms = 10}); });
    target->flags |= unit_flag::flyer;
    target->altitude = 64;
    hit();
    CHECK(battle->activity.is(BattleActivity::FlyerCrashing));
}
