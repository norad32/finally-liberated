#include "battle/combat/firing.hpp"
#include "battle/weapons/launch.hpp"
#include "fl/battle.hpp"
#include "fl/battle/event.hpp"
#include "fl/battle/phase.hpp"
#include "fl/battle/unit.hpp"
#include "fl/game.hpp"
#include "fl/io/catalog.hpp"
#include "fl/io/reader.hpp"
#include "support/skirmish.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <vector>

namespace
{

struct Firing : test_support::Skirmish
{
    Firing()
    {
        session->pointer = 0;
        shooter->target = 1;
        shooter->movement = 6;
        shooter->position.facing = board::standing(4);
        type.speed = 4;
        foe.armour.front() = {10, 10, 10, 10, 10};
    }

    void fire() { fireSelected(game.get(), "test"); }
};

} // namespace

TEST_CASE_METHOD(Firing, "FireSelected_Should_LaunchOneShotPerWeapon", "[battle][firing]")
{
    fire();
    CHECK(battle->shot_count == 1);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_ReportOneShot_If_UnitFiresTwoWeapons", "[battle][firing]")
{
    type.count = 2;
    type.first.at(1) = 1;
    type.second.at(1) = 80;
    type.weapon.at(1) = &gun;
    recordEvents();
    fire();
    REQUIRE(battle->shot_count == 2);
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
    CHECK(shooter->uses == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_KeepMovement_If_UnitMayMoveAndFire", "[battle][firing]")
{
    fire();
    CHECK(shooter->movement == 6);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_EndMovement_If_UnitMovesOrFires", "[battle][firing]")
{
    shooter->flags |= 0x10000U;
    fire();
    CHECK(shooter->movement == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_CostMovement_If_UnitFiresAndMoves", "[battle][firing]")
{
    shooter->flags |= 0x20000U;
    fire();
    CHECK(shooter->movement == 2);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_DoNothing_If_NoEnemyIsInRange", "[battle][firing]")
{
    gun.range = 2;
    fire();
    CHECK(battle->shot_count == 0);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_WaitForTurn_If_VehicleFacesAway", "[battle][firing]")
{
    shooter->position.facing = board::standing(0);
    fire();
    CHECK((battle->turn_pending && (battle->shot_count == 0)));
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_SpendWholeDetachment_If_WeaponNeedsGroupFire", "[battle][firing]")
{
    gun.flags = 0x40U;
    Unit & mate = add(type, 0, {.x = 6, .y = 10});
    mate.uses = 1;
    fire();
    CHECK(mate.uses == 0);
}

TEST_CASE_METHOD(Firing, "FireCell_Should_LaunchBarrageAtTile", "[battle][firing]")
{
    gun.flags = 0x20000000U;
    fireCell(game.get(), {.x = 10, .y = 14});
    CHECK(battle->shot_count == 1);
}

TEST_CASE_METHOD(Firing, "FireCell_Should_DoNothing_If_WeaponNeedsLineOfSight", "[battle][firing]")
{
    fireCell(game.get(), {.x = 10, .y = 14});
    CHECK(battle->shot_count == 0);
}

TEST_CASE_METHOD(Firing, "SnapFire_Should_ReactToEnemyThatActed", "[battle][firing]")
{
    target->flags |= 0x800000U;
    shooter->snapFireShots = 1;
    CHECK(snapFire(game.get(), target));
}

TEST_CASE_METHOD(Firing, "SnapFire_Should_StaySilent_If_EnemyDidNothing", "[battle][firing]")
{
    shooter->snapFireShots = 1;
    CHECK_FALSE(snapFire(game.get(), target));
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepOnlyShotsThatHit", "[battle][firing]")
{
    battle->shot_count = 2;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(battle);
    CHECK(battle->shot_count == 1);
}

TEST_CASE_METHOD(Firing, "ReleaseMisses_Should_KeepMissesFlying", "[battle][firing]")
{
    battle->shot_count = 2;
    battle->shots.at(1).land(combat::ImpactResult::Penetrated);
    releaseMisses(battle);
    CHECK(battle->trail_count == 1);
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
        REQUIRE(battle->shot_count == 1);
        return battle->shots.front();
    }
};

} // namespace

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchBarrageThatHopsSeveralTimes", "[battle][firing]")
{
    const Projectile & shot = launch(1);
    CHECK(((shot.missile == Missile::Barrage) && (shot.payload >= 3) && (shot.payload <= 6)));
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchWarpMissileAtTarget", "[battle][firing]")
{
    const Projectile & shot = launch(2);
    CHECK(((shot.missile == Missile::Warp) && (shot.target == 1)));
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_LaunchVortexMissile", "[battle][firing]")
{
    CHECK((launch(4).missile == Missile::Vortex));
}

TEST_CASE_METHOD(MissileLaunch, "FireSelected_Should_FollowMissileToItsTarget", "[battle][firing]")
{
    launch(2);
    CHECK(battle->phase.is(Phase::FollowingShotToTile));
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_SkipDisabledWeapon", "[battle][firing]")
{
    type.count = 2;
    type.weapon.at(1) = &gun;
    type.first.at(1) = 1;
    shooter->disabled_slots = 1;
    fire();
    CHECK(battle->shot_count == 1);
}

TEST_CASE_METHOD(Firing, "FireSelected_Should_UseUpMissileLauncher_If_WarlordFiresIt", "[battle][firing]")
{
    constexpr int thirdBank = 2;
    type.key = 1504;
    type.flags = 0x70U;
    type.count = 4;
    type.mount.front() = 3;
    shooter->mounted.at(3) = &gun;
    shooter->flags |= unit_flag::titan;
    shooter->uses = weapon_bank::cost(thirdBank);
    battle->bank = thirdBank;
    shooter->art = target->art = nullptr;
    timing->recoil.at(thirdBank).fill({.ms = {10}, .count = 1});
    // A zero-length idle pose would never advance.
    shooter->memberDelays.fill(1);
    target->memberDelays.fill(1);
    fire();
    game->screen = Screen::Battle;
    battle->speed = 1;
    game->timers.schedule(battle->animation, battle, 10, 0);
    REQUIRE((shooter->disabled_slots & binary::bit(3)) == 0U);

    for (uint32_t now = 10; now <= 40; now += 10)
    {
        pollGame(game.get(), now);
    }

    CHECK((shooter->disabled_slots & binary::bit(3)) != 0U);
}

TEST_CASE("FireSelected_Should_WaitForNextUnit_If_KustomGunDestroysItself", "[battle][firing]")
{
    // One volley in ten misfires.
    for (uint32_t i = 0; i < 100; i++)
    {
        Firing firing;
        firing.gun.flags = weapon_flag::effectClass | weapon_flag::kustomKannon;
        firing.game->rng.counter = i;
        firing.fire();

        if ((firing.shooter->flags & unit_flag::destroyed) != 0U)
        {
            CHECK(firing.battle->phase.is(Phase::UnitDone));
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
        firing.battle->fields = true;
        rebuildFields(firing.session);
        firing.game->rng.counter = i;
        firing.fire();
        REQUIRE(firing.battle->shot_count == 1);

        if (firing.battle->shots.front().redirected && (firing.battle->shots.front().cell.y == 14) &&
            (firing.battle->shots.front().cell.x == 10))
        {
            CHECK(firing.battle->shots.front().target == 1);
            return;
        }
    }

    FAIL("No deflected shot");
}
