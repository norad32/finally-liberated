#include "battle/weapons/firing.hpp"
#include "fl/battle/battle_activity.hpp"
#include "fl/battle/board.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/grid.hpp"
#include "fl/battle/projectiles.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalogue.hpp"
#include "fl/io/reader.hpp"
#include "support/two_units.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

namespace
{

struct Firing : test_support::TwoUnits
{
    Firing()
    {
        session->cursor = 0;
        shooter->target = 1;
        shooter->movementPoints = 6;
        shooter->position.facing = board::standing(4);
        type.halfMovementRate = 4;
        foe.armour.front() = {10, 10, 10, 10, 10};
    }

    void fire() { fireSelected(*game, "test"); }
};

} // namespace

TEST_CASE_METHOD(Firing, "FireSelected_Should_LaunchOneShotPerWeapon", "[battle][firing]")
{
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_ReportOneShot_If_UnitFiresTwoWeapons", "[battle][firing]")
{
    type.count = 2;
    type.weaponsInSlot.at(1) = 1;
    type.baseHitChance.at(1) = 80;
    type.weapon.at(1) = &gun;
    recordEvents();
    fire();
    REQUIRE(battle->shotCount == 2);
    CHECK(std::ranges::count(events, Event{battle_event::ShotFired{.unitIndex = 0, .weapon = &gun}}) == 1);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_ReportMissingTarget_If_NoEnemyIsInRange", "[battle][firing]")
{
    gun.range = 2;
    recordEvents();
    fire();
    CHECK(events ==
          std::vector<Event>{battle_event::ActionTraced{.site = "test", .unitIndex = 0}, battle_event::TargetMissing{}});
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_SpendTheWeapon", "[battle][firing]")
{
    fire();
    CHECK(shooter->shotsRemaining == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_KeepMovement_If_UnitMayMoveAndFire", "[battle][firing]")
{
    fire();
    CHECK(shooter->movementPoints == 6);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_EndMovement_If_UnitMovesOrFires", "[battle][firing]")
{
    shooter->flags |= 0x10000U;
    fire();
    CHECK(shooter->movementPoints == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_CostMovement_If_UnitFiresAndMoves", "[battle][firing]")
{
    shooter->flags |= 0x20000U;
    fire();
    CHECK(shooter->movementPoints == 2);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_DoNothing_If_NoEnemyIsInRange", "[battle][firing]")
{
    gun.range = 2;
    fire();
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_WaitForRotation_If_VehicleFacesAway", "[battle][firing]")
{
    shooter->position.facing = board::standing(0);
    fire();
    CHECK((battle->rotationPending && (battle->shotCount == 0)));
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_SpendWholeDetachment_If_WeaponNeedsGroupFire", "[battle][firing]")
{
    gun.flags = 0x40U;
    Unit & mate = add(type, 0, {.x = 6, .y = 10});
    mate.shotsRemaining = 1;
    fire();
    CHECK(mate.shotsRemaining == 0);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_LaunchBarrageAtTile", "[battle][firing]")
{
    gun.flags = 0x20000000U;
    fireAtLocation(*game, {.x = 10, .y = 14});
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_WaitForItsImpact_If_EarlierImpactWasForgotten", "[battle][firing]")
{
    gun.flags = 0x20000000U;
    battle->impactForgotten = true;
    REQUIRE(fireAtLocation(*game, {.x = 10, .y = 14}));
    CHECK_FALSE(battle->impactForgotten);
}

TEST_CASE_METHOD(Firing, "FireAtLocation_Should_DoNothing_If_WeaponNeedsLineOfSight", "[battle][firing]")
{
    fireAtLocation(*game, {.x = 10, .y = 14});
    CHECK(battle->shotCount == 0);
}

TEST_CASE_METHOD(Firing, "SnapFire_Should_ReactToEnemyThatActed", "[battle][firing]")
{
    target->flags |= 0x800000U;
    shooter->snapFireShots = 1;
    CHECK(snapFire(*game, *target));
}

TEST_CASE_METHOD(Firing, "SnapFire_Should_StaySilent_If_EnemyDidNothing", "[battle][firing]")
{
    shooter->snapFireShots = 1;
    CHECK_FALSE(snapFire(*game, *target));
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepOnlyShotsThatHit", "[battle][firing]")
{
    battle->shotCount = 2;
    battle->shots.front().weapon = battle->shots.at(1).weapon = &gun;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(*battle);
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepMissesFlying", "[battle][firing]")
{
    battle->shotCount = 2;
    battle->shots.front().weapon = battle->shots.at(1).weapon = &gun;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(*battle);
    CHECK(battle->trailCount == 1);
}

namespace
{

// Two squad members have two shots each. Every shot hits and penetrates.
struct SquadFire : Firing
{
    int hitsBy(uint32_t unitClass)
    {
        type.flags = unitClass;
        type.weaponsInSlot.front() = 4;
        type.baseHitChance.front() = 120;
        gun.penetration = 100;
        foe.flags = unit_type_flag::infantry;
        shooter->flags |= unit_flag::squad;
        shooter->squadMemberDelays = {1, 0, 0, 0, 1};
        target->flags |= unit_flag::squad;
        target->squadMemberDelays.fill(1);
        fire();
        REQUIRE(battle->shotCount == 1);
        return battle->shots.front().hits;
    }
};

} // namespace

TEST_CASE_METHOD(SquadFire, "FireSelected_Should_FireOneShotPerSquadMember_If_SquadIsInfantry", "[battle][firing]")
{
    CHECK(hitsBy(unit_type_flag::infantry) == 2);
}

TEST_CASE_METHOD(SquadFire, "FireSelected_Should_FireEveryShot_If_SquadRidesBikes", "[battle][firing]")
{
    CHECK(hitsBy(0x80U) == 4);
}

TEST_CASE_METHOD(SquadFire, "FireSelected_Should_FireEveryShot_If_SquadIsCavalry", "[battle][firing]")
{
    CHECK(hitsBy(0x30U) == 4);
}

namespace
{

struct MissileLaunch : Firing
{
    Projectile & launch(uint32_t kind)
    {
        constexpr uint32_t special = 0x80000000U;
        gun.flags = special | kind;
        fire();
        REQUIRE(battle->shotCount == 1);
        return battle->shots.front();
    }
};

} // namespace

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchBarrageThatHopsSeveralTimes", "[battle][firing]")
{
    const Projectile & shot = launch(1);
    const int hops = std::get<BarrageShot>(shot.data).hops;
    CHECK(((hops >= 3) && (hops <= 6)));
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchWarpMissileAtTarget", "[battle][firing]")
{
    const Projectile & shot = launch(2);
    CHECK(((std::get<WarpShot>(shot.data).damage >= 3) && (shot.target == 1)));
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchVortexMissile", "[battle][firing]")
{
    CHECK(launch(4).flight.endHeight == board::elevationStep);
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_FollowMissileToItsTarget", "[battle][firing]")
{
    launch(2);
    CHECK(battle->activity.is(BattleActivity::FollowingShotToTile));
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_SkipDisabledWeapon", "[battle][firing]")
{
    type.count = 2;
    type.weapon.at(1) = &gun;
    type.weaponsInSlot.at(1) = 1;
    shooter->disabledWeaponSlotsAndDrive = 1;
    fire();
    CHECK(battle->shotCount == 1);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_UseUpMissileLauncher_If_WarlordFiresIt", "[battle][firing]")
{
    type.key = 1504;
    type.flags = 0x70U;
    type.count = 4;
    type.lastBankStarts.front() = 3;
    shooter->weaponSlots.at(3) = &gun;
    shooter->flags |= unit_flag::titan;
    shooter->shotsRemaining = weapon_bank::cost(weapon_bank::oneShot);
    battle->bank = weapon_bank::oneShot;
    shooter->art = target->art = nullptr;
    timing->recoil.at(weapon_bank::oneShot).fill({.ms = {10}, .count = 1});
    // A zero-length idle pose would never advance.
    shooter->squadMemberDelays.fill(1);
    target->squadMemberDelays.fill(1);
    fire();
    game->screen = Screen::Battle;
    battle->speed = 1;
    game->timers.schedule(battle->animation, battle, 10, 0);
    REQUIRE((shooter->disabledWeaponSlotsAndDrive & binary::bit(3)) == 0U);

    for (uint32_t now = 10; now <= 40; now += 10)
    {
        pollGame(game.get(), now);
    }

    CHECK((shooter->disabledWeaponSlotsAndDrive & binary::bit(3)) != 0U);
}

TEST_CASE("FireSelected_Should_WaitForNextUnit_If_KustomKannonDestroysItself", "[battle][firing]")
{
    // One volley in ten misfires.
    for (uint32_t i = 0; i < 100; i++)
    {
        Firing firing;
        firing.gun.flags = weapon_flag::effectClass | weapon_flag::kustomKannon;
        firing.game->random.counter = i;
        firing.fire();

        if ((firing.shooter->flags & unit_flag::destroyed) != 0U)
        {
            CHECK(firing.battle->activity.is(BattleActivity::UnitDone));
            return;
        }
    }

    FAIL("No misfire");
}

TEST_CASE("FireSelected_Should_FollowTarget_If_DeflectingDragsterIsRightBesideIt", "[battle][firing]")
{
    for (uint32_t i = 0; i < 100; i++)
    {
        Firing firing;
        const UnitType dragster{.key = unit_key::dragster, .count = 0};
        firing.add(dragster, 1, {.x = 10, .y = 15});
        firing.gun.flags = weapon_flag::indirectClass;
        firing.battle->deflectorShields = true;
        rebuildDeflectorShields(*firing.session);
        firing.game->random.counter = i;
        firing.fire();
        REQUIRE(firing.battle->shotCount == 1);

        if (firing.battle->shots.front().redirected && (firing.battle->shots.front().tile.y == 14) &&
            (firing.battle->shots.front().tile.x == 10))
        {
            CHECK(firing.battle->shots.front().target == 1);
            return;
        }
    }

    FAIL("No deflected shot");
}
